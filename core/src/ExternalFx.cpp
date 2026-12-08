#include "ExternalFx.hpp"

#include "Effects.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

/// @file ExternalFx.cpp
/// @brief The audio and MIDI link to the effects stick.

namespace {

constexpr int ccCount = 22;
constexpr int unitCount = fx::stardustUnits;   ///< Stardust units: a stereo pair of the card each.
constexpr const char* audioName = "_Gadget";  ///< The gadget card, as ALSA names it ("UAC2_Gadget", "UAC1_Gadget").
constexpr const char* midiName = "f_midi";    ///< The gadget's MIDI port.
constexpr std::int64_t ownerHoldMs = 300;     ///< A slot keeps the effect this long after its last block.
constexpr std::int64_t idleCloseMs = 10000;   ///< The card is closed after this long unused.

/// @brief Whether a USB host (the effects stick) has the gadget configured. Without one nothing
///        clocks the gadget's sound card: a stream on it stalls, and closing a stalled stream
///        waits on it for ever - on the UI thread.
bool hostConnected()
{
    std::FILE* f = std::fopen("/sys/class/udc/fe980000.usb/state", "r");
    if (!f)
        return false;
    char state[32] = {};
    const bool ok = std::fgets(state, sizeof state, f) != nullptr;
    std::fclose(f);
    return ok && std::strncmp(state, "configured", 10) == 0;
}

std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// @brief A single-producer, single-consumer ring of stereo frames.
struct Ring {
    static constexpr std::size_t capacity = 1u << 14;   ///< frames, a power of two (~0.34 s)
    std::vector<float> data = std::vector<float>(capacity * 2);
    std::atomic<std::size_t> written{0}, read{0};

    std::size_t fill() const { return written.load(std::memory_order_acquire) - read.load(std::memory_order_acquire); }

    /// @brief Producer: add frames; @p at(i, l, r) supplies frame i. What does not fit is dropped.
    template <typename F>
    void push(unsigned int frames, F at)
    {
        std::size_t w = written.load(std::memory_order_relaxed);
        const std::size_t r = read.load(std::memory_order_acquire);
        for (unsigned int i = 0; i < frames && w - r < capacity; ++i, ++w) {
            float* slot = &data[(w & (capacity - 1)) * 2];
            at(i, slot[0], slot[1]);
        }
        written.store(w, std::memory_order_release);
    }

    /// @brief Consumer: take up to @p frames; @p put(i, l, r) receives frame i. @return frames taken.
    template <typename F>
    unsigned int pop(unsigned int frames, F put)
    {
        std::size_t r = read.load(std::memory_order_relaxed);
        const std::size_t w = written.load(std::memory_order_acquire);
        unsigned int n = 0;
        for (; n < frames && r != w; ++n, ++r) {
            const float* slot = &data[(r & (capacity - 1)) * 2];
            put(n, slot[0], slot[1]);
        }
        read.store(r, std::memory_order_release);
        return n;
    }

    /// @brief Consumer: drop frames so no more than @p keep are left.
    void trim(std::size_t keep)
    {
        const std::size_t w = written.load(std::memory_order_acquire);
        const std::size_t r = read.load(std::memory_order_relaxed);
        if (w - r > keep)
            read.store(w - keep, std::memory_order_release);
    }
};

}  // namespace

/// @brief One Stardust on the host: a stereo pair of the card, its rings and who uses it.
struct Unit {
    Ring toDevice;     ///< engine -> host
    Ring fromDevice;   ///< host -> engine
    bool primed = false;   ///< reader side of fromDevice: enough has arrived to play steadily (engine thread)
    std::atomic<const void*> owner{nullptr};
    std::atomic<std::int64_t> lastUse{-1000000};
};

struct ExternalFx::Impl {
    // audio
    ma_context context{};
    bool contextReady = false;
    ma_device device{};
    bool deviceReady = false;
    unsigned int openedRate = 0;
    std::int64_t nextAudioTry = 0;
    std::atomic<bool> running{false};
    std::atomic<int> units{0};                       ///< units the open card carries (its channels / 2)
    unsigned int playChannels = 2, captureChannels = 2;
    std::array<Unit, unitCount> unit;
    std::atomic<unsigned int> engineBlock{256}, deviceBlock{256};

    // MIDI: unit N on channel N
    std::unique_ptr<RtMidiOut> midiOut;
    bool midiOpen = false;
    bool midiFailed = false;   ///< RtMidi has failed once already (reported then, not again)
    std::int64_t nextMidiCheck = 0;
    std::array<std::array<int, ccCount>, unitCount> cc{};   ///< last value of each CC per unit, -1 until set

    /// @brief When any unit was last used (poll opens the card while one is).
    std::int64_t lastUse() const
    {
        std::int64_t last = -1000000;
        for (const Unit& u : unit) last = std::max(last, u.lastUse.load(std::memory_order_relaxed));
        return last;
    }

    /// @brief Frames either ring may hold before it is trimmed: two of both blocks, plus room.
    std::size_t slack() const { return 2u * (engineBlock.load(std::memory_order_relaxed) + deviceBlock.load(std::memory_order_relaxed)) + 256u; }
    std::size_t target() const { return engineBlock.load(std::memory_order_relaxed) + deviceBlock.load(std::memory_order_relaxed); }

    static void callback(ma_device* device, void* output, const void* input, ma_uint32 frames);
    void openAudio(unsigned int rate);
    void closeAudio();
    void checkMidi();
    void sendCc(int u, int index);
};

void ExternalFx::Impl::callback(ma_device* device, void* output, const void* input, ma_uint32 frames)
{
    auto* impl = static_cast<Impl*>(device->pUserData);
    impl->deviceBlock.store(frames, std::memory_order_relaxed);
    const float* in = static_cast<const float*>(input);
    float* out = static_cast<float*>(output);
    const unsigned int ic = impl->captureChannels, oc = impl->playChannels;
    std::fill(out, out + static_cast<std::size_t>(frames) * oc, 0.0f);
    const int units = impl->units.load(std::memory_order_relaxed);
    for (int k = 0; k < units; ++k) {
        Unit& u = impl->unit[static_cast<std::size_t>(k)];
        const unsigned int a = 2u * static_cast<unsigned int>(k);
        // what the host sends back on this pair, for the engine to collect
        u.fromDevice.push(frames, [=](unsigned int i, float& l, float& r) { l = in[i * ic + a]; r = in[i * ic + a + 1]; });
        // what the engine sent, out on this pair; a backlog from the clocks drifting is dropped
        if (u.toDevice.fill() > frames + impl->slack())
            u.toDevice.trim(impl->target());
        u.toDevice.pop(frames, [=](unsigned int i, float l, float r) { out[i * oc + a] = l; out[i * oc + a + 1] = r; });
    }
}

void ExternalFx::Impl::openAudio(unsigned int rate)
{
    if (!contextReady) {
        const ma_backend backends[] = {ma_backend_alsa};
        ma_context_config config = ma_context_config_init();
        contextReady = ma_context_init(backends, 1, &config, &context) == MA_SUCCESS;
        if (!contextReady)
            return;
    }
    ma_device_info* playback = nullptr;
    ma_device_info* capture = nullptr;
    ma_uint32 playbackCount = 0, captureCount = 0;
    if (ma_context_get_devices(&context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS)
        return;
    const ma_device_info* out = nullptr;
    const ma_device_info* in = nullptr;
    for (ma_uint32 i = 0; i < playbackCount && !out; ++i)
        if (std::strstr(playback[i].name, audioName) && playback[i].id.alsa[0] == ':')
            out = &playback[i];
    for (ma_uint32 i = 0; i < captureCount && !in; ++i)
        if (std::strstr(capture[i].name, audioName) && capture[i].id.alsa[0] == ':')
            in = &capture[i];
    if (!out || !in)
        return;   // no gadget (or the stick is not plugged in): try again later

    ma_device_config config = ma_device_config_init(ma_device_type_duplex);
    config.playback.pDeviceID = &out->id;
    config.playback.format = ma_format_f32;
    config.playback.channels = 0;   // the card's own count: every stereo pair is a unit
    config.capture.pDeviceID = &in->id;
    config.capture.format = ma_format_f32;
    config.capture.channels = 0;
    config.sampleRate = rate;   // miniaudio converts if the engine is not at the gadget's 48 kHz
    config.periodSizeInFrames = 256;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.dataCallback = &Impl::callback;
    config.pUserData = this;
    if (ma_device_init(&context, &config, &device) != MA_SUCCESS) {
        std::fprintf(stderr, "stardust: the gadget card would not open\n");
        return;
    }
    deviceReady = true;
    playChannels = device.playback.channels;
    captureChannels = device.capture.channels;
    units.store(std::clamp(static_cast<int>(std::min(playChannels, captureChannels) / 2), 0, unitCount), std::memory_order_relaxed);
    for (Unit& u : unit) u.primed = false;
    if (ma_device_start(&device) != MA_SUCCESS) {
        std::fprintf(stderr, "stardust: the gadget card would not start\n");
        closeAudio();
        return;
    }
    openedRate = rate;
    running.store(true, std::memory_order_release);
    std::printf("stardust: audio -> %s (%u Hz, %u/%u channels: %d unit%s)\n", device.playback.name, rate, playChannels,
                captureChannels, units.load(), units.load() == 1 ? "" : "s");
}

void ExternalFx::Impl::closeAudio()
{
    running.store(false, std::memory_order_release);
    if (deviceReady)
        ma_device_uninit(&device);
    deviceReady = false;
    openedRate = 0;
    units.store(0, std::memory_order_relaxed);
}

void ExternalFx::Impl::checkMidi()
{
    try {
        if (!midiOut)
            midiOut = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "groovecan stardust");
        int found = -1;
        const unsigned int ports = midiOut->getPortCount();
        for (unsigned int i = 0; i < ports && found < 0; ++i)
            if (midiOut->getPortName(i).find(midiName) != std::string::npos)
                found = static_cast<int>(i);
        if (found < 0 && midiOpen) {   // the port went away: the stick (or the gadget) is gone
            midiOut->closePort();
            midiOpen = false;
            std::printf("stardust: MIDI port gone\n");
        } else if (found >= 0 && !midiOpen) {
            midiOut->openPort(static_cast<unsigned int>(found), "groovecan stardust");
            midiOpen = true;
            std::printf("stardust: MIDI -> %s\n", midiOut->getPortName(static_cast<unsigned int>(found)).c_str());
            for (int u = 0; u < unitCount; ++u)   // the session's values win over whatever the host loaded
                for (int i = 0; i < ccCount; ++i)
                    sendCc(u, i);
        }
    } catch (const RtMidiError& error) {
        if (!midiFailed)   // once: without an ALSA sequencer it would say so every check
            std::fprintf(stderr, "stardust: MIDI: %s\n", error.getMessage().c_str());
        midiFailed = true;
        midiOpen = false;
        nextMidiCheck += 30000;
    }
}

void ExternalFx::Impl::sendCc(int u, int index)
{
    const int value = cc[static_cast<std::size_t>(u)][static_cast<std::size_t>(index)];
    if (!midiOpen || value < 0)
        return;
    const std::vector<unsigned char> message = {static_cast<unsigned char>(0xB0 | u), static_cast<unsigned char>(index + 1),
                                                static_cast<unsigned char>(value)};
    try {
        midiOut->sendMessage(&message);
    } catch (const RtMidiError&) {
        midiOpen = false;   // found again, and everything resent, at the next check
    }
}

ExternalFx::ExternalFx() : impl(std::make_unique<Impl>())
{
    for (auto& unit : impl->cc) unit.fill(-1);
    fx::setExternal(&ExternalFx::hook, this);
}

ExternalFx::~ExternalFx()
{
    fx::setExternal(nullptr, nullptr);
    impl->closeAudio();
    if (impl->contextReady)
        ma_context_uninit(&impl->context);
}

void ExternalFx::poll(unsigned int engineRate)
{
    const std::int64_t now = nowMs();
    if (now >= impl->nextMidiCheck) {
        impl->nextMidiCheck = now + 2000;
        impl->checkMidi();
    }

    // the card is open only while a slot uses the effect
    const bool wanted = now - impl->lastUse() < idleCloseMs && engineRate > 0;
    const bool host = hostConnected();
    if (impl->deviceReady && !host) {
        // the stick went away: the stream has stalled, and closing it would hang this thread, so
        // it is let go of instead - left open, and a new one opened once the stick is back
        impl->running.store(false, std::memory_order_release);
        impl->units.store(0, std::memory_order_relaxed);
        impl->deviceReady = false;
        impl->openedRate = 0;
        std::fprintf(stderr, "stardust: the effects host is gone; its stream is left behind\n");
        return;
    }
    if (impl->deviceReady) {
        const bool failed = ma_device_get_state(&impl->device) != ma_device_state_started;
        if (!wanted || failed || engineRate != impl->openedRate) {
            if (failed)
                std::fprintf(stderr, "stardust: the gadget card stopped\n");
            impl->closeAudio();
            impl->nextAudioTry = now + (failed ? 2000 : 0);
        }
    } else if (wanted && host && now >= impl->nextAudioTry) {
        impl->nextAudioTry = now + 3000;
        impl->openAudio(engineRate);
    }
}

void ExternalFx::setCc(int unit, int cc, int value)
{
    if (unit < 0 || unit >= unitCount || cc < 1 || cc > ccCount)
        return;
    const int clamped = std::clamp(value, 0, 127);
    int& last = impl->cc[static_cast<std::size_t>(unit)][static_cast<std::size_t>(cc - 1)];
    if (last == clamped)
        return;
    last = clamped;
    impl->sendCc(unit, cc - 1);
}

bool ExternalFx::audioLinked() const { return impl->running.load(std::memory_order_acquire); }
bool ExternalFx::midiLinked() const { return impl->midiOpen; }
int ExternalFx::units() const { return impl->running.load(std::memory_order_acquire) ? impl->units.load(std::memory_order_relaxed) : 0; }
bool ExternalFx::inUse() const { return nowMs() - impl->lastUse() < 1000; }
bool ExternalFx::inUse(int unit) const
{
    return unit >= 0 && unit < unitCount && nowMs() - impl->unit[static_cast<std::size_t>(unit)].lastUse.load(std::memory_order_relaxed) < 1000;
}

bool ExternalFx::hook(void* context, const void* owner, int unit, float* left, float* right, unsigned int frames, float send,
                      float ret)
{
    Impl& s = *static_cast<ExternalFx*>(context)->impl;
    if (unit < 0 || unit >= unitCount)
        return false;
    Unit& u = s.unit[static_cast<std::size_t>(unit)];
    const std::int64_t now = nowMs();
    // one slot per unit: another holds it until it has been left alone for a moment
    const void* holder = u.owner.load(std::memory_order_acquire);
    if (holder != owner && now - u.lastUse.load(std::memory_order_relaxed) < ownerHoldMs)
        return false;
    u.owner.store(owner, std::memory_order_release);
    u.lastUse.store(now, std::memory_order_relaxed);   // also asks poll() to open the card
    if (!s.running.load(std::memory_order_acquire) || unit >= s.units.load(std::memory_order_relaxed))
        return false;   // no link, or the card has too few channels for this unit: the signal passes

    s.engineBlock.store(frames, std::memory_order_relaxed);
    u.toDevice.push(frames, [=](unsigned int i, float& l, float& r) { l = left[i] * send; r = right[i] * send; });

    // what came back: start once a steady amount has arrived, keep the backlog near that amount
    const std::size_t target = s.target();
    if (!u.primed) {
        if (u.fromDevice.fill() < target + frames) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return true;
        }
        u.primed = true;
    }
    if (u.fromDevice.fill() > target + frames + s.slack())
        u.fromDevice.trim(target + frames);
    const unsigned int got = u.fromDevice.pop(frames, [=](unsigned int i, float l, float r) { left[i] = l * ret; right[i] = r * ret; });
    if (got < frames) {   // ran dry: silence, and wait for a steady amount again
        std::fill(left + got, left + frames, 0.0f);
        std::fill(right + got, right + frames, 0.0f);
        u.primed = false;
    }
    return true;
}
