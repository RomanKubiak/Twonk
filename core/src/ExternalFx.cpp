#include "ExternalFx.hpp"

#include "Effects.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#endif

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

/// @brief Keeps a ring near its target fill while the two clocks on either side of it drift:
///        a PI loop on the (smoothed) fill gives the rate to read or write it at, near 1.
struct Steer {
    static constexpr double kp = 1.0e-5;     ///< per frame of error
    static constexpr double ki = 4.0e-6;     ///< per frame of error, per second
    static constexpr double tau = 0.3;       ///< seconds, smoothing of the fill
    static constexpr double limit = 0.02;    ///< the rate stays within 1 +- this
    double average = -1.0;
    double integral = 0.0;   ///< kept across re-primes: it is the learned drift

    double update(double fill, double target, double seconds)
    {
        if (average < 0.0)
            average = fill;
        average += (fill - average) * std::min(1.0, seconds / tau);
        const double error = average - target;
        integral = std::clamp(integral + error * ki * seconds, -limit, limit);
        return 1.0 + std::clamp(error * kp + integral, -limit, limit);
    }
    void restart(double fill) { average = fill; }
    double drift() const { return integral; }
};

/// @brief A 4-point Hermite interpolator over a stereo stream fed one frame at a time.
struct Interpolator {
    float l[4] = {}, r[4] = {};
    double phase = 1.0;   ///< position between frames 1 and 2 of the history

    void feed(float left, float right)
    {
        l[0] = l[1]; l[1] = l[2]; l[2] = l[3]; l[3] = left;
        r[0] = r[1]; r[1] = r[2]; r[2] = r[3]; r[3] = right;
    }
    static float at(const float* y, float t)
    {
        const float c1 = 0.5f * (y[2] - y[0]);
        const float c2 = y[0] - 2.5f * y[1] + 2.0f * y[2] - 0.5f * y[3];
        const float c3 = 0.5f * (y[3] - y[0]) + 1.5f * (y[1] - y[2]);
        return ((c3 * t + c2) * t + c1) * t + y[1];
    }
    void get(float& left, float& right) const
    {
        const float t = static_cast<float>(phase);
        left = at(l, t);
        right = at(r, t);
    }
};

}  // namespace

/// @brief One Stardust on the host: a stereo pair of the card, its rings and who uses it.
struct Unit {
    Ring toDevice;     ///< engine -> host
    Ring fromDevice;   ///< host -> engine
    bool primed = false;   ///< reader side of fromDevice: enough has arrived to play steadily (engine thread)
    // engine thread: the rings are written and read at a rate steered to their fill, so the
    // card's clock (the host's, really) drifting from the engine's makes no gaps
    Steer steerOut, steerIn;
    Interpolator writer, reader;
    std::vector<float> scratch = std::vector<float>(2 * 8192);
    std::atomic<float> rateOut{1.0f}, rateIn{1.0f};   ///< for the log
    std::atomic<unsigned int> starved{0};             ///< card callbacks short of what the engine sent
    std::atomic<const void*> owner{nullptr};
    std::atomic<std::int64_t> lastUse{-1000000};
    // what happened, for the log: blocks sent, refused (another slot holds the unit), unlinked,
    // times it started playing back and ran dry, and the loudest frame sent and received
    std::atomic<unsigned int> sent{0}, refused{0}, unlinked{0}, primes{0}, dry{0};
    std::atomic<float> peakSent{0.0f}, peakBack{0.0f};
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
    std::atomic<std::int64_t> lastCallback{-1000000};   ///< when the card last ran its callback
    std::atomic<bool> gadgetRestarting{false};          ///< reset(): the gadget is being restarted
    std::int64_t resetUntil = 0;                         ///< reset(): reported as under way till then
    std::int64_t openedAt = 0;                           ///< when the card was last opened
    std::int64_t nextAutoReset = 0;                      ///< a stalled card resets the link at most this often
    std::int64_t nextReport = 0;                         ///< when poll() next logs the units
    std::atomic<float> peakWritten{0.0f};                ///< loudest sample the callback gave the card
    std::atomic<unsigned int> callbackFrames{0};         ///< frames the callback was asked for, for the log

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
    /// @brief How much must have come back before it plays: both blocks and a margin, which grows
    ///        each time a unit runs dry (the host delivers in bursts as big as its own buffer).
    std::size_t target() const
    {
        return engineBlock.load(std::memory_order_relaxed) + deviceBlock.load(std::memory_order_relaxed) + margin.load(std::memory_order_relaxed);
    }
    std::atomic<unsigned int> margin{128};   ///< frames, see target()
    std::atomic<std::int64_t> lastDry{0};    ///< when a unit last ran dry; the margin shrinks back after a quiet while
    std::int64_t nextShrink = 0;
    /// @brief What toDevice is kept near: enough for the card's next block whatever the engine's.
    std::size_t outTarget() const { return engineBlock.load(std::memory_order_relaxed) + deviceBlock.load(std::memory_order_relaxed) + 128u; }

    static void callback(ma_device* device, void* output, const void* input, ma_uint32 frames);
    void openAudio(unsigned int rate);
    void closeAudio();
    void checkMidi();
    void sendCc(int u, int index);
};

void ExternalFx::Impl::callback(ma_device* device, void* output, const void* input, ma_uint32 frames)
{
    auto* impl = static_cast<Impl*>(device->pUserData);
#ifdef __linux__
    // miniaudio leaves this thread at normal priority, where the engine and the rest preempt it
    // long enough to overrun the card (and lose what the host sent): realtime, under the engine
    static thread_local bool raised = false;
    if (!raised) {
        raised = true;
        sched_param param{};
        param.sched_priority = 74;
        pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);
    }
#endif
    impl->deviceBlock.store(frames, std::memory_order_relaxed);
    impl->lastCallback.store(nowMs(), std::memory_order_relaxed);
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
        if (u.toDevice.fill() > impl->outTarget() + impl->slack())
            u.toDevice.trim(impl->outTarget());
        if (u.toDevice.pop(frames, [=](unsigned int i, float l, float r) { out[i * oc + a] = l; out[i * oc + a + 1] = r; }) < frames &&
            u.toDevice.fill() == 0 && u.sent.load(std::memory_order_relaxed) > 0)
            u.starved.fetch_add(1, std::memory_order_relaxed);
    }
    float peak = impl->peakWritten.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < static_cast<std::size_t>(frames) * oc; ++i) peak = std::max(peak, std::fabs(out[i]));
    impl->peakWritten.store(peak, std::memory_order_relaxed);
    impl->callbackFrames.fetch_add(frames, std::memory_order_relaxed);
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
    // exclusive: the card itself ("hw"); shared, miniaudio puts dmix / dsnoop in between, and
    // dmix on the gadget plays a moment and then nothing at all reaches the USB host
    config.playback.shareMode = ma_share_mode_exclusive;
    config.capture.shareMode = ma_share_mode_exclusive;
    config.sampleRate = rate;   // miniaudio converts if the engine is not at the gadget's 48 kHz
    config.periodSizeInFrames = 256;
    // a deep buffer on the card: the engine thread or the system busy for a moment must not
    // overrun the capture side (each overrun loses what the host sent); the latency is set by
    // the rings' targets, not by this
    config.periods = 8;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.dataCallback = &Impl::callback;
    config.pUserData = this;
    if (ma_device_init(&context, &config, &device) != MA_SUCCESS) {
        std::fprintf(stderr, "stardust: the gadget card would not open\n");
        return;
    }
    deviceReady = true;
    openedAt = nowMs();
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

    // the margin grown by units running dry comes back down while none does (the rings are
    // steered to the new target slowly, so the latency changes without a gap)
    if (now >= impl->nextShrink) {
        impl->nextShrink = now + 15000;
        const unsigned int m = impl->margin.load(std::memory_order_relaxed);
        if (m > 128u && now - impl->lastDry.load(std::memory_order_relaxed) > 30000)
            impl->margin.store(m - 128u, std::memory_order_relaxed);
    }

    // while a unit is in use: what each did, every half minute
    if (now >= impl->nextReport) {
        impl->nextReport = now + 30000;
        std::string line;
        for (int k = 0; k < unitCount; ++k) {
            Unit& u = impl->unit[static_cast<std::size_t>(k)];
            if (now - u.lastUse.load(std::memory_order_relaxed) > 30000)
                continue;
            const auto db = [](float v) { char t[16]; if (v > 1e-6f) std::snprintf(t, sizeof t, "%.1f", 20.0 * std::log10(v)); else std::snprintf(t, sizeof t, "-inf"); return std::string(t); };
            char part[320];
            std::snprintf(part, sizeof part, "  U%d sent %u refused %u unlinked %u primes %u dry %u starved %u out %s back %s fill %zu/%zu rate %.4f/%.4f", k + 1,
                          u.sent.exchange(0), u.refused.exchange(0), u.unlinked.exchange(0), u.primes.exchange(0), u.dry.exchange(0), u.starved.exchange(0),
                          db(u.peakSent.exchange(0.0f)).c_str(), db(u.peakBack.exchange(0.0f)).c_str(), u.toDevice.fill(), u.fromDevice.fill(),
                          static_cast<double>(u.rateOut.load()), static_cast<double>(u.rateIn.load()));
            line += part;
        }
        if (!line.empty())
            std::printf("stardust:%s (callback %lld ms ago, blocks %u/%u + margin %u, card got %u frames peak %.3f, %u/%u ch)\n", line.c_str(),
                        static_cast<long long>(now - impl->lastCallback.load(std::memory_order_relaxed)), impl->engineBlock.load(),
                        impl->deviceBlock.load(), impl->margin.load(), impl->callbackFrames.exchange(0), static_cast<double>(impl->peakWritten.exchange(0.0f)),
                        impl->playChannels, impl->captureChannels);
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
        // open, but its callback has not run for a while (or ever): the host is not clocking the
        // gadget (after the core or the host restarted, say). Its thread waits in ALSA for ever, and
        // closing it would wait on that thread - here, on the UI thread - so it is let go of, and
        // the link reset (the gadget restarted, the host told to start again)
        const std::int64_t heard = std::max(impl->openedAt, impl->lastCallback.load(std::memory_order_relaxed));
        if (now - heard > 2000) {
            impl->running.store(false, std::memory_order_release);
            impl->units.store(0, std::memory_order_relaxed);
            impl->deviceReady = false;
            impl->openedRate = 0;
            impl->nextAudioTry = now + 3000;
            // reset even if no slot wants it now: the stream left behind holds the card, and no
            // later open could succeed until the gadget restarts
            const bool resetNow = now >= impl->nextAutoReset;
            std::fprintf(stderr, "stardust: the gadget card stalled (the host sends nothing); it is left behind%s\n",
                         resetNow ? ", and the link reset" : "");
            if (resetNow) {
                impl->nextAutoReset = now + 60000;
                reset();
            }
            return;
        }
        const bool failed = ma_device_get_state(&impl->device) != ma_device_state_started;
        if (!wanted || failed || engineRate != impl->openedRate) {
            if (failed)
                std::fprintf(stderr, "stardust: the gadget card stopped\n");
            impl->closeAudio();
            impl->nextAudioTry = now + (failed ? 2000 : 0);
        }
    } else if (wanted && host && now >= impl->nextAudioTry && !impl->gadgetRestarting.load(std::memory_order_acquire)) {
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
bool ExternalFx::streaming() const
{
    return impl->running.load(std::memory_order_acquire) && nowMs() - impl->lastCallback.load(std::memory_order_relaxed) < 1000;
}

bool ExternalFx::resetting() const
{
    return impl->gadgetRestarting.load(std::memory_order_acquire) || nowMs() < impl->resetUntil;
}

void ExternalFx::reset()
{
    if (impl->gadgetRestarting.load(std::memory_order_acquire))
        return;
    const std::int64_t now = nowMs();
    // the host first, while the port still reaches it: it saves, quits and starts again
    if (impl->midiOpen) {
        const std::vector<unsigned char> restart = {0xF0, 0x7D, 0x47, 0x43, 0x52, 0xF7};
        try {
            impl->midiOut->sendMessage(&restart);
        } catch (const RtMidiError&) {
        }
    }
    // the card: closed while it still runs; one the host has stopped clocking would never
    // close (the call waits on it), so that one is let go of instead
    if (impl->deviceReady) {
        if (streaming()) {
            impl->closeAudio();
        } else {
            impl->running.store(false, std::memory_order_release);
            impl->units.store(0, std::memory_order_relaxed);
            impl->deviceReady = false;
            impl->openedRate = 0;
        }
    }
    for (Unit& u : impl->unit) u.primed = false;
    impl->nextAudioTry = now + 4000;
    impl->nextMidiCheck = now + 3000;
    impl->resetUntil = now + 12000;
    impl->gadgetRestarting.store(true, std::memory_order_release);
    std::printf("stardust: reset - the host is told to restart, the gadget restarts\n");
    // the gadget, a moment later (the SysEx is on its way out through it)
    std::thread([this] {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const int status = std::system("sudo -n /bin/systemctl restart groovecan-gadget");
        if (status != 0)
            std::fprintf(stderr, "stardust: restarting the gadget failed (%d)\n", status);
        impl->gadgetRestarting.store(false, std::memory_order_release);
    }).detach();
}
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
    if (holder != owner && now - u.lastUse.load(std::memory_order_relaxed) < ownerHoldMs) {
        u.refused.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    u.owner.store(owner, std::memory_order_release);
    u.lastUse.store(now, std::memory_order_relaxed);   // also asks poll() to open the card
    if (!s.running.load(std::memory_order_acquire) || unit >= s.units.load(std::memory_order_relaxed)) {
        u.unlinked.fetch_add(1, std::memory_order_relaxed);
        return false;   // no link, or the card has too few channels for this unit: the signal passes
    }
    u.sent.fetch_add(1, std::memory_order_relaxed);
    {
        float peak = u.peakSent.load(std::memory_order_relaxed);
        for (unsigned int i = 0; i < frames; ++i) peak = std::max({peak, std::fabs(left[i] * send), std::fabs(right[i] * send)});
        u.peakSent.store(peak, std::memory_order_relaxed);
    }

    s.engineBlock.store(frames, std::memory_order_relaxed);
    const double seconds = frames / 48000.0;

    // out: written at a rate that keeps the backlog near its target as the card takes it
    {
        const double step = u.steerOut.update(static_cast<double>(u.toDevice.fill()), static_cast<double>(s.outTarget()), seconds);
        u.rateOut.store(static_cast<float>(step), std::memory_order_relaxed);
        float* out = u.scratch.data();
        const unsigned int room = static_cast<unsigned int>(u.scratch.size() / 2);
        unsigned int n = 0;
        for (unsigned int i = 0; i < frames; ++i) {
            u.writer.feed(left[i] * send, right[i] * send);
            u.writer.phase -= 1.0;
            while (u.writer.phase < 1.0 && n < room) {   // between history frames 1 and 2
                u.writer.get(out[2 * n], out[2 * n + 1]);
                ++n;
                u.writer.phase += step;
            }
        }
        u.toDevice.push(n, [=](unsigned int k, float& l, float& r) { l = out[2 * k]; r = out[2 * k + 1]; });
    }

    // what came back: start once a steady amount has arrived, then read it at a rate that keeps
    // the backlog near that amount
    const std::size_t target = s.target();
    if (!u.primed) {
        if (u.fromDevice.fill() < target + frames) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return true;
        }
        u.primed = true;
        u.primes.fetch_add(1, std::memory_order_relaxed);
        u.steerIn.restart(static_cast<double>(u.fromDevice.fill()));
    }
    if (u.fromDevice.fill() > target + frames + s.slack()) {
        u.fromDevice.trim(target + frames);
        u.steerIn.restart(static_cast<double>(target + frames));
    }
    const double rate = u.steerIn.update(static_cast<double>(u.fromDevice.fill()), static_cast<double>(target + frames), seconds);
    u.rateIn.store(static_cast<float>(rate), std::memory_order_relaxed);
    unsigned int got = 0;
    bool empty = false;
    float peak = u.peakBack.load(std::memory_order_relaxed);
    for (; got < frames; ++got) {
        while (u.reader.phase >= 1.0) {
            float l = 0.0f, r = 0.0f;
            if (u.fromDevice.pop(1, [&](unsigned int, float a, float b) { l = a; r = b; }) == 0) {
                empty = true;
                break;
            }
            u.reader.feed(l, r);
            u.reader.phase -= 1.0;
        }
        if (empty)
            break;
        float l, r;
        u.reader.get(l, r);
        left[got] = l * ret;
        right[got] = r * ret;
        peak = std::max({peak, std::fabs(left[got]), std::fabs(right[got])});
        u.reader.phase += rate;
    }
    u.peakBack.store(peak, std::memory_order_relaxed);
    if (got < frames) {   // ran dry: silence, and wait for a steady amount again
        u.dry.fetch_add(1, std::memory_order_relaxed);
        s.margin.store(std::min(s.margin.load(std::memory_order_relaxed) + 128u, 2048u), std::memory_order_relaxed);
        s.lastDry.store(now, std::memory_order_relaxed);
        std::fill(left + got, left + frames, 0.0f);
        std::fill(right + got, right + frames, 0.0f);
        u.primed = false;
    }
    return true;
}
