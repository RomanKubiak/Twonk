#include "Engine.hpp"

#include "ChannelMixer.hpp"
#include "MidiNames.hpp"
#include "DrumSynth.hpp"
#include "Sequencer.hpp"
#include "Tb303.hpp"

static_assert(Engine::tb303Count == ChannelMixer::tb303Tracks, "each 303 has its mixer track");
#include "SfzEngine.hpp"
#include "SpscQueue.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

/// @file Engine.cpp
/// @brief Audio callback, lock-free trigger queue and sample clock.

namespace {

/// @brief A trigger crossing from the control thread to the audio thread through the queue.
struct NoteEvent {
    enum class Type { on, off, cc, bend, drum, modOn, modOff };  ///< Note on/off, CC or pitch bend for an SFZ slot, or a drum synth hit.
    Type type = Type::on;                   ///< What this event does.
    int slot = 0;                           ///< SFZ slot (= track), or drum synth voice.
    int key = 0;                            ///< MIDI key, CC number, or the 14-bit bend value.
    int value = 0;                          ///< Velocity or CC value.
    std::uint32_t delay = 0;                ///< Frames to wait after reaching the audio thread.
    DrumSynth::Hit hit{};                   ///< What a drum synth hit plays.
    float amount = 0.0f;                    ///< Depth of an input modulation start.
};

}  // namespace

/// @brief Make the calling thread flush denormal floats to zero (once per thread). Filters decaying
///        into silence otherwise reach values the FPU can handle only slowly.
void flushDenormals()
{
    thread_local bool done = false;
    if (done)
        return;
    done = true;
#if defined(__aarch64__)
    std::uint64_t fpcr = 0;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" : : "r"(fpcr | (1ull << 24)));  // FZ
#elif defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040);  // FTZ | DAZ
#endif
}

/// @brief Time spent in each stage of the audio callbacks, for the load report.
struct StageClock {
    static constexpr int count = 10;
    std::array<std::atomic<std::uint64_t>, count> nanos{};  ///< Accumulated per stage.
    std::atomic<std::uint64_t> framesSeen{0};                ///< Playback frames over the same time.
    using Clock = std::chrono::steady_clock;
    Clock::time_point mark;
    void start() { mark = Clock::now(); }
    void lap(int stage)
    {
        const Clock::time_point now = Clock::now();
        nanos[static_cast<std::size_t>(stage)].fetch_add(static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(now - mark).count()), std::memory_order_relaxed);
        mark = now;
    }
};

/// @brief Opaque backend state: miniaudio context/device, the SFZ engine, the trigger queue, the clock.
struct Engine::Impl {
    ma_context context{};                   ///< miniaudio context (bound to the ALSA backend).
    ma_device device{};                     ///< Playback device driving the callback.
    bool contextReady = false;              ///< Whether @ref context needs uninit.
    bool deviceReady = false;               ///< Whether @ref device needs uninit.
    std::unique_ptr<RtMidiOut> midiOut;     ///< MIDI out to the Teensy/RP2350 (opened later).
    SfzEngine sfz;                          ///< The SFZ sample engine (liquidsfz).
    DrumSynth drums;                        ///< The drum synth voices.
    std::array<Tb303, tb303Count> tb303;    ///< The 303s, each with its acid sequencer.
    std::vector<float> tb303Buffer = std::vector<float>(8192);    ///< one voice's block
    std::vector<float> tb303Left = std::vector<float>(8192);      ///< ... as its strip's left and right
    std::vector<float> tb303Right = std::vector<float>(8192);
    std::vector<float> tb303Input = std::vector<float>(8192);     ///< the input, mono, for FILTER IN
    ChannelMixer mixer;                     ///< Inserts, faders, sends and buses of every track.
    SpscQueue<NoteEvent, 1024> events;      ///< Control thread -> audio thread triggers.
    /// @brief Delayed events waiting on the audio thread (ratchet sub-hits); @c delay counts down.
    std::array<NoteEvent, 512> pending{};
    std::size_t pendingCount = 0;           ///< Used entries of @ref pending.
    std::array<NoteEvent, 512> due{};       ///< Scratch: pending events falling due this block.
    std::atomic<std::uint64_t> frames{0};   ///< Sample clock: frames rendered since start.
    /// @brief Output analysis: one-pole band splits (state kept across blocks) and the published
    ///        per-block levels, which the control thread reads for the visualizer mod sources.
    struct Analysis {
        float lowState = 0.0f;   ///< Low-pass state of the ~200 Hz split.
        float bandState = 0.0f;  ///< Low-pass state of the ~3 kHz split.
        float lowCoef = 0.0f;    ///< One-pole coefficient for the low split.
        float bandCoef = 0.0f;   ///< One-pole coefficient for the high split.
        std::atomic<float> rms{0.0f}, peak{0.0f}, low{0.0f}, mid{0.0f}, high{0.0f};
        void setSampleRate(unsigned int rate);
        void process(const float* out, ma_uint32 frameCount, ma_uint32 channels);
    } analysis;
    StageClock stages;                      ///< Playback callback stages.
    StageClock captureStages;               ///< Capture callback stages.
    ma_device capture{};                    ///< Input device: metered, and mixed when its fader is up.
    bool captureReady = false;              ///< Whether @ref capture needs uninit.
    std::vector<float> captureScratch = std::vector<float>(8192 * 2);  ///< The input after its effects.
    LevelMeter outputMeter;                 ///< Levels of the mixdown.
    LoudnessMeter outputLoudness;           ///< Loudness of the mixdown.
    LevelMeter inputMeter;                  ///< Levels of the input.
    LoudnessMeter inputLoudness;            ///< Loudness of the input.
    std::vector<ma_device_info> playbackInfos;  ///< Last enumerated playback devices (stable ids).
    Engine::Config requested;               ///< Config the stream was opened with (for reopen).
    int audioIndex = -1;                     ///< Current audio device index; -1 = system default.
    int midiIndex = -1;                      ///< Current MIDI port index; -1 = none open.
    std::string configPath;                  ///< Persistence file, or empty to disable it.
    std::string audioName;                   ///< Chosen audio device name (empty = default).
    std::string midiName;                    ///< Chosen MIDI port name (empty = none).
    std::string inputName;                   ///< Chosen input device name (empty = the output's own).
    std::vector<ma_device_info> captureInfos;   ///< Last enumerated input devices.

    /// @brief Write the chosen audio/MIDI names to @ref configPath (no-op if it is empty).
    void save() const;

    /// @brief miniaudio realtime callback: drain triggers, render the SFZ engine, advance the clock.
    static void callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount);
    /// @brief miniaudio callback of the input device: measure it.
    static void captureCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount);
    /// @brief Open the input of the interface being played through (optional: failure is not fatal).
    void openCapture(unsigned int sampleRate);
    void closeCapture();                    ///< @brief Close the input device.
    /// @brief Hand one event to its engine at @p frame within the current block. Audio thread.
    void dispatch(const NoteEvent& event, unsigned int frame);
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
    std::fprintf(file, "audioin=%s\n", inputName.c_str());
    std::fclose(file);
}

void Engine::Impl::Analysis::setSampleRate(unsigned int rate)
{
    const auto coef = [rate](float hz) { return 1.0f - std::exp(-6.28318530718f * hz / static_cast<float>(rate)); };
    lowCoef = coef(200.0f);
    bandCoef = coef(3000.0f);
    lowState = bandState = 0.0f;
}

void Engine::Impl::Analysis::process(const float* out, ma_uint32 frameCount, ma_uint32 channels)
{
    if (frameCount == 0 || channels == 0)
        return;
    float sum = 0.0f, top = 0.0f, lowSum = 0.0f, midSum = 0.0f, highSum = 0.0f;
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        float x = 0.0f;
        for (ma_uint32 c = 0; c < channels; ++c)
            x += out[i * channels + c];
        x /= static_cast<float>(channels);
        lowState += lowCoef * (x - lowState);
        bandState += bandCoef * (x - bandState);
        const float lowPart = lowState;
        const float midPart = bandState - lowState;
        const float highPart = x - bandState;
        sum += x * x;
        top = std::max(top, std::fabs(x));
        lowSum += lowPart * lowPart;
        midSum += midPart * midPart;
        highSum += highPart * highPart;
    }
    const float n = static_cast<float>(frameCount);
    rms.store(std::sqrt(sum / n), std::memory_order_relaxed);
    peak.store(top, std::memory_order_relaxed);
    low.store(std::sqrt(lowSum / n), std::memory_order_relaxed);
    mid.store(std::sqrt(midSum / n), std::memory_order_relaxed);
    high.store(std::sqrt(highSum / n), std::memory_order_relaxed);
}

void Engine::Impl::callback(ma_device* device, void* output, const void* input, ma_uint32 frameCount)
{
    (void)input;
    auto* impl = static_cast<Impl*>(device->pUserData);

    flushDenormals();
    impl->stages.start();
    impl->sfz.applyPendingLoads();  // swap in new SFZ instruments before routing this block's notes

    // Immediate events play at the block start; delayed ones join the pending list. liquidsfz
    // needs each slot's events in time order, so the immediate ones go first, then the pending
    // ones that fall due in this block, sorted by their frame offset.
    NoteEvent event;
    while (impl->events.pop(event)) {
        if (event.delay == 0 || impl->pendingCount == impl->pending.size())
            impl->dispatch(event, 0);
        else
            impl->pending[impl->pendingCount++] = event;
    }
    std::array<NoteEvent, 512>& due = impl->due;
    std::size_t dueCount = 0;
    for (std::size_t i = 0; i < impl->pendingCount;) {
        NoteEvent& p = impl->pending[i];
        if (p.delay < frameCount) {
            due[dueCount++] = p;
            p = impl->pending[--impl->pendingCount];  // swap-remove; order is restored below
        } else {
            p.delay -= frameCount;
            ++i;
        }
    }
    std::sort(due.begin(), due.begin() + static_cast<std::ptrdiff_t>(dueCount),
              [](const NoteEvent& a, const NoteEvent& b) { return a.delay < b.delay; });
    for (std::size_t i = 0; i < dueCount; ++i)
        impl->dispatch(due[i], due[i].delay);

    float* out = static_cast<float*>(output);
    const ma_uint32 channels = device->playback.channels;
    StageClock& clock = impl->stages;
    clock.lap(0);  // events
    impl->mixer.beginBlock(frameCount);
    clock.lap(1);  // input share
    impl->sfz.render(out, frameCount, channels);        // into miniaudio's pre-silenced buffer, through the mixer
    clock.lap(2);  // sampler (and its tracks' mixer work)
    impl->drums.render(out, frameCount, channels);
    clock.lap(3);  // drum synth (and its tracks' mixer work)
    // the 303s: always rendered, so their sequencers keep time with the transport even when
    // a voice is out of the mix; an idle Open303 costs next to nothing
    {
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->tb303Input.size()));
        const float* inL = impl->mixer.inputLeft();
        const float* inR = impl->mixer.inputRight();
        for (ma_uint32 i = 0; i < n; ++i)
            impl->tb303Input[i] = 0.5f * (inL[i] + inR[i]);
    }
    // each through its own mixer track, as a sequencer track goes: trim, inserts, EQ and
    // compressor, fader and pan (its LEVEL and PAN), sends, meter; an idle one is skipped there
    for (int v = 0; v < tb303Count; ++v) {
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->tb303Buffer.size()));
        impl->tb303[static_cast<std::size_t>(v)].render(impl->tb303Buffer.data(), n, impl->tb303Input.data());
        std::copy_n(impl->tb303Buffer.data(), n, impl->tb303Left.data());
        std::copy_n(impl->tb303Buffer.data(), n, impl->tb303Right.data());
        impl->mixer.addTrack(ChannelMixer::tb303Track(v), impl->tb303Left.data(), impl->tb303Right.data(), n, out, channels);
    }
    impl->mixer.addInput(out, frameCount, channels);    // the input, if its fader or a send is up
    impl->mixer.endBlock(out, frameCount, channels);    // the send buses
    clock.lap(4);  // buses
    impl->mixer.processMaster(out, frameCount, channels);
    clock.lap(5);  // master
    impl->analysis.process(out, frameCount, channels);  // levels for the visualizer
    clock.lap(6);  // analysis
    impl->outputMeter.process(out, channels > 1 ? out + 1 : out, frameCount, channels);
    clock.lap(7);  // meter
    impl->outputLoudness.process(out, frameCount);
    clock.lap(8);  // loudness
    clock.framesSeen.fetch_add(frameCount, std::memory_order_relaxed);
    impl->frames.fetch_add(frameCount, std::memory_order_relaxed);
}

void Engine::Impl::captureCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount)
{
    (void)output;
    auto* impl = static_cast<Impl*>(device->pUserData);
    const float* in = static_cast<const float*>(input);
    const ma_uint32 channels = device->capture.channels;
    flushDenormals();
    StageClock& clock = impl->captureStages;
    clock.start();
    // the input's effects; the meters hear them, and so does the mix when the input's fader is up
    const std::size_t samples = static_cast<std::size_t>(frameCount) * channels;
    if (samples <= impl->captureScratch.size() && impl->mixer.processInput(in, impl->captureScratch.data(), frameCount, channels))
        in = impl->captureScratch.data();
    impl->mixer.pushInput(in, frameCount, channels);  // for the steps that modulate their sound with it
    clock.lap(0);
    impl->inputMeter.process(in, channels > 1 ? in + 1 : in, frameCount, channels);
    clock.lap(1);
    impl->inputLoudness.process(in, frameCount);
    clock.lap(2);
    clock.framesSeen.fetch_add(frameCount, std::memory_order_relaxed);
}

void Engine::Impl::openCapture(unsigned int sampleRate)
{
    closeCapture();

    // Prefer the input of the same interface as the output (the names match on ALSA).
    ma_device_info* playback = nullptr;
    ma_device_info* inputs = nullptr;
    ma_uint32 playbackCount = 0;
    ma_uint32 inputCount = 0;
    ma_device_id id{};
    bool found = false;
    if (ma_context_get_devices(&context, &playback, &playbackCount, &inputs, &inputCount) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < inputCount && !found; ++i) {
            const char* wanted = inputName.empty() ? device.playback.name : inputName.c_str();
            if (std::strcmp(inputs[i].name, wanted) == 0) {
                id = inputs[i].id;
                found = true;
            }
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 2;
    config.capture.pDeviceID = found ? &id : nullptr;
    config.sampleRate = sampleRate;
    config.periodSizeInMilliseconds = 20;  // only meters listen: no need for a tight period
    config.dataCallback = &Impl::captureCallback;
    config.pUserData = this;
    if (ma_device_init(&context, &config, &capture) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: no audio input\n");
        return;
    }
    captureReady = true;
    inputMeter.setSampleRate(capture.sampleRate);
    inputLoudness.configure(capture.sampleRate, capture.capture.channels);
    if (ma_device_start(&capture) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: audio input failed to start\n");
        closeCapture();
        return;
    }
    std::printf("engine: audio input -> %s (%u Hz, %u ch)\n", capture.capture.name, capture.sampleRate, capture.capture.channels);
}

void Engine::Impl::closeCapture()
{
    if (captureReady)
        ma_device_uninit(&capture);
    captureReady = false;
}

void Engine::Impl::dispatch(const NoteEvent& event, unsigned int frame)
{
    switch (event.type) {
    case NoteEvent::Type::cc:
        sfz.sendCc(event.slot, event.key, event.value, frame);
        return;
    case NoteEvent::Type::bend:
        sfz.pitchBend(event.slot, event.key, frame);
        return;
    case NoteEvent::Type::on:
        sfz.noteOn(event.slot, event.key, event.value, frame);
        return;
    case NoteEvent::Type::off:
        sfz.noteOff(event.slot, event.key, frame);
        return;
    case NoteEvent::Type::drum:
        drums.hit(event.slot, event.hit, frame);
        return;
    case NoteEvent::Type::modOn:
    case NoteEvent::Type::modOff:
        mixer.inputMod(event.slot, event.type == NoteEvent::Type::modOn, event.key, event.amount,
                       static_cast<unsigned int>(event.value), frame);
        return;
    }
}

Engine::Engine() : impl(std::make_unique<Impl>())
{
    impl->sfz.setMixer(&impl->mixer);
    impl->drums.setMixer(&impl->mixer);
}

Engine::~Engine()
{
    stop();
}

bool Engine::start()
{
    return start(Config{});
}

/// @brief Open the first hardware playback card that will take @p config, in backend order.
///
/// ALSA's "default" is card 0, and card numbers follow USB enumeration order, so after a
/// reboot card 0 can be a MIDI-only device (the odyssey board) with no PCM at all. Then
/// "default" never opens, and without this the engine would retry it for ever.
/// @param[in,out] config device config; its playback id is set to the card that opened.
/// @param[out] id storage for that id, which @p config points into.
/// @return the opened card's name, or "" if none would open.
/// @brief Whether a card is the core's own USB gadget (the Stardust link, "UAC2_Gadget"). It is
///        never the main interface: with the effects stick unplugged nothing clocks it, so a
///        stream on it stalls - and the engine waiting on it froze the whole UI. ExternalFx
///        opens it itself, only while a STARDUST insert uses it.
static bool isGadget(const ma_device_info& info)
{
    return std::strstr(info.name, "UAC2") != nullptr;
}

static std::string openFirstCard(ma_context& context, ma_device_config& config, ma_device_id& id,
                                 ma_device& device)
{
    ma_device_info* playback = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, &playback, &count, nullptr, nullptr) != MA_SUCCESS)
        return {};
    for (ma_uint32 i = 0; i < count; ++i) {
        if (playback[i].id.alsa[0] != ':' || isGadget(playback[i]))  // hardware cards only, as in audioDevices()
            continue;
        id = playback[i].id;
        config.playback.pDeviceID = &id;
        if (ma_device_init(&context, &config, &device) == MA_SUCCESS)
            return playback[i].name;
    }
    config.playback.pDeviceID = nullptr;
    return {};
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
    std::string fallbackCard;
    if (ma_device_init(&impl->context, &deviceConfig, &impl->device) != MA_SUCCESS) {
        ma_device_id cardId{};
        fallbackCard = openFirstCard(impl->context, deviceConfig, cardId, impl->device);
        if (fallbackCard.empty()) {
            std::fprintf(stderr, "engine: ma_device_init failed (default and every card)\n");
            stop();
            return false;
        }
        std::fprintf(stderr, "engine: default device would not open, using %s\n", fallbackCard.c_str());
    }
    impl->deviceReady = true;

    activeSampleRate = impl->device.sampleRate;
    activeChannels = impl->device.playback.channels;
    impl->requested = config;
    impl->audioIndex = -1;
    if (!fallbackCard.empty()) {  // show the card actually playing as the selected one
        const std::vector<AudioDevice> devices = audioDevices();
        for (std::size_t i = 0; i < devices.size(); ++i)
            if (devices[i].name == fallbackCard)
                impl->audioIndex = static_cast<int>(i);
    }

    // Prepare the sample engine before the callback can run.
    impl->sfz.setOutputSampleRate(activeSampleRate);
    impl->drums.setSampleRate(activeSampleRate);
    for (Tb303& tb : impl->tb303) tb.setSampleRate(activeSampleRate);
    impl->mixer.setSampleRate(activeSampleRate);
    impl->analysis.setSampleRate(activeSampleRate);
    impl->outputMeter.setSampleRate(activeSampleRate);
    impl->outputLoudness.configure(activeSampleRate, activeChannels);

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
    if (!impl->captureReady)  // otherwise the persisted device already opened its input
        impl->openCapture(activeSampleRate);
    return true;
}

void Engine::stop()
{
    impl->midiOut.reset();
    impl->closeCapture();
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

namespace {
/// @brief A delay in seconds as whole frames at @p rate (0 before the device is open).
std::uint32_t delayFrames(double seconds, unsigned int rate)
{
    return seconds > 0.0 && rate > 0 ? static_cast<std::uint32_t>(seconds * rate + 0.5) : 0u;
}
}

bool Engine::loadSfz(int slot, const std::string& sfzPath)
{
    return impl->sfz.loadInstrument(slot, sfzPath);
}

void Engine::unloadSfz(int slot)
{
    impl->sfz.unloadInstrument(slot);
}

void Engine::sampleNoteOn(int slot, int key, int velocity, double delaySeconds)
{
    impl->events.push(NoteEvent{NoteEvent::Type::on, slot, key, velocity, delayFrames(delaySeconds, activeSampleRate)});
}

void Engine::sampleNoteOff(int slot, int key)
{
    impl->events.push(NoteEvent{NoteEvent::Type::off, slot, key, 0, 0});
}

void Engine::sampleCc(int slot, int cc, int value)
{
    impl->events.push(NoteEvent{NoteEvent::Type::cc, slot, cc, value, 0});
}

void Engine::samplePitchBend(int slot, int value)
{
    impl->events.push(NoteEvent{NoteEvent::Type::bend, slot, std::clamp(value, 0, 16383), 0, 0});
}

void Engine::drumHit(int voice, DrumSynth::Hit hit, double gateSeconds, double delaySeconds)
{
    hit.gate = delayFrames(gateSeconds, activeSampleRate);
    NoteEvent event;
    event.type = NoteEvent::Type::drum;
    event.slot = voice;
    event.delay = delayFrames(delaySeconds, activeSampleRate);
    event.hit = hit;
    impl->events.push(event);
}

void Engine::inputMod(int track, int mode, float depth, double lengthSeconds)
{
    if (mode <= 0)
        return;
    static unsigned int nextId = 1;  // control thread only
    const unsigned int id = nextId++;
    NoteEvent on;
    on.type = NoteEvent::Type::modOn;
    on.slot = track;
    on.key = mode;
    on.value = static_cast<int>(id);
    on.amount = depth;
    impl->events.push(on);
    NoteEvent off = on;
    off.type = NoteEvent::Type::modOff;
    off.delay = std::max<std::uint32_t>(1u, delayFrames(lengthSeconds, activeSampleRate));
    impl->events.push(off);
}

void Engine::setDrumParam(int voice, int param, float value)
{
    impl->drums.setParam(voice, param, value);
}


void Engine::setTrackTrim(int track, float gain)
{
    impl->mixer.setTrim(track, gain);
}

void Engine::setSend(int track, int bus, float gain)
{
    impl->mixer.setSend(track, bus, gain);
}

void Engine::setTb303Param(int voice, int param, float value)
{
    if (voice >= 0 && voice < tb303Count) impl->tb303[static_cast<std::size_t>(voice)].setParam(param, value);
}

void Engine::setTb303Step(int voice, int step, int key, int octave, bool accent, bool slide, bool gate, bool tie)
{
    if (voice < 0 || voice >= tb303Count) return;
    Tb303::Step s;
    s.key = key;
    s.octave = octave;
    s.accent = accent;
    s.slide = slide;
    s.gate = gate;
    s.tie = tie;
    impl->tb303[static_cast<std::size_t>(voice)].setStep(step, s);
}

Tb303::Status Engine::tb303Status(int voice) const
{
    return voice >= 0 && voice < tb303Count ? impl->tb303[static_cast<std::size_t>(voice)].status() : Tb303::Status{};
}

void Engine::setTb303Transport(bool running, double bpm)
{
    for (Tb303& tb : impl->tb303) tb.setTransport(running, bpm);
}

void Engine::setInputMix(float gainLeft, float gainRight)
{
    impl->mixer.setInputMix(gainLeft, gainRight);
}

void Engine::setInputSend(int bus, float gain)
{
    impl->mixer.setInputSend(bus, gain);
}

void Engine::setMasterLevel(float gain)
{
    impl->mixer.setMasterLevel(gain);
}

void Engine::setBusLevel(int bus, float gain)
{
    impl->mixer.setBusLevel(bus, gain);
}

LevelMeter::Reading Engine::busLevels(int bus) const
{
    return running ? impl->mixer.busLevel(bus) : LevelMeter::Reading{};
}

void Engine::setInsertType(int slot, int type)
{
    impl->mixer.setInsertType(slot, type);
}

void Engine::setInsertParam(int slot, int param, float value)
{
    impl->mixer.setInsertParam(slot, param, value);
}

float Engine::insertReduction(int slot) const
{
    return running ? impl->mixer.reduction(slot) : 0.0f;
}

std::string Engine::loadReport()
{
    // share of real time each stage took since the last report, then start over
    auto report = [&](StageClock& clock, const char* const* names, int count) {
        const double seconds = static_cast<double>(clock.framesSeen.exchange(0)) / std::max(1u, activeSampleRate);
        std::string out;
        double total = 0.0;
        for (int i = 0; i < count; ++i) {
            const double share = seconds > 0.0 ? static_cast<double>(clock.nanos[static_cast<std::size_t>(i)].exchange(0)) * 1e-9 / seconds * 100.0 : 0.0;
            total += share;
            char part[48];
            std::snprintf(part, sizeof part, " %s %.1f", names[i], share);
            out += part;
        }
        char head[32];
        std::snprintf(head, sizeof head, "%.1f%% =", total);
        return head + out;
    };
    static constexpr const char* playback[] = {"events", "input", "sampler", "drums", "buses", "master", "analysis", "meter", "loudness"};
    static constexpr const char* captureNames[] = {"fx+ring", "meter", "loudness"};
    return "audio " + report(impl->stages, playback, 9) + "  |  input " + report(impl->captureStages, captureNames, 3);
}

uint64_t Engine::framesRendered() const
{
    return impl->frames.load(std::memory_order_relaxed);
}

Engine::BusLevels Engine::inputLevels() const
{
    BusLevels bus;
    bus.available = running && impl->captureReady;
    if (bus.available) {
        bus.level = impl->inputMeter.read();
        bus.loudness = impl->inputLoudness.read();
    }
    return bus;
}

Engine::BusLevels Engine::outputLevels() const
{
    BusLevels bus;
    bus.available = running;
    if (bus.available) {
        bus.level = impl->outputMeter.read();
        bus.loudness = impl->outputLoudness.read();
    }
    return bus;
}

LevelMeter::Reading Engine::trackLevels(int slot) const
{
    return running ? impl->mixer.level(slot) : LevelMeter::Reading{};
}

void Engine::setTrackMix(int slot, float gainLeft, float gainRight)
{
    impl->mixer.setMix(slot, gainLeft, gainRight);
}

void Engine::resetLoudness()
{
    if (!running)
        return;
    impl->outputLoudness.reset();
    if (impl->captureReady)
        impl->inputLoudness.reset();
}

Engine::AudioLevels Engine::levels() const
{
    AudioLevels result;
    if (!running)
        return result;
    const Impl::Analysis& a = impl->analysis;
    result.rms = a.rms.load(std::memory_order_relaxed);
    result.peak = a.peak.load(std::memory_order_relaxed);
    result.low = a.low.load(std::memory_order_relaxed);
    result.mid = a.mid.load(std::memory_order_relaxed);
    result.high = a.high.load(std::memory_order_relaxed);
    return result;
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
        if (playback[i].id.alsa[0] != ':' || isGadget(playback[i]))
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

    impl->closeCapture();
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
    impl->analysis.setSampleRate(activeSampleRate);
    impl->sfz.setOutputSampleRate(activeSampleRate);
    impl->drums.setSampleRate(activeSampleRate);
    for (Tb303& tb : impl->tb303) tb.setSampleRate(activeSampleRate);
    impl->mixer.setSampleRate(activeSampleRate);
    impl->outputMeter.setSampleRate(activeSampleRate);
    impl->outputLoudness.configure(activeSampleRate, activeChannels);

    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: setAudioDevice start failed\n");
        return false;
    }
    impl->openCapture(activeSampleRate);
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

std::vector<Engine::AudioDevice> Engine::audioInputs()
{
    std::vector<AudioDevice> result;
    impl->captureInfos.clear();
    if (!impl->contextReady)
        return result;
    ma_device_info* inputs = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&impl->context, nullptr, nullptr, &inputs, &count) != MA_SUCCESS)
        return result;
    for (ma_uint32 i = 0; i < count; ++i) {
        if (inputs[i].id.alsa[0] != ':' || isGadget(inputs[i]))  // hardware cards only, as for the outputs
            continue;
        impl->captureInfos.push_back(inputs[i]);
        result.push_back({inputs[i].name, inputs[i].isDefault != 0});
    }
    return result;
}

bool Engine::setAudioInput(int index)
{
    const bool pick = index >= 0 && index < static_cast<int>(impl->captureInfos.size());
    impl->inputName = pick ? impl->captureInfos[static_cast<std::size_t>(index)].name : std::string();
    impl->save();
    if (running)
        impl->openCapture(activeSampleRate);
    return impl->captureReady;
}

int Engine::currentAudioInput() const
{
    if (impl->inputName.empty())
        return -1;
    for (std::size_t i = 0; i < impl->captureInfos.size(); ++i)
        if (impl->inputName == impl->captureInfos[i].name)
            return static_cast<int>(i);
    return -1;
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
        else if (text.rfind("audioin=", 0) == 0)
            impl->inputName = text.substr(8);   // before the output, whose reopen opens the input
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
            if (samePort(ports[i], midiWanted)) {   // the ALSA numbers change between boots
                setMidiPort(static_cast<int>(i));
                break;
            }
        }
    }
}
