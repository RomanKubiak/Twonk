#include "MixerLink.hpp"

#include "AUDIO/Asrc.hpp"
#include "CORE/Realtime.hpp"

#include "miniaudio.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

/// @file MixerLink.cpp
/// @brief The mixer's sound card: its watcher thread, its two callbacks and the streams.

namespace {
constexpr const char* cardName = "twonk mixer";   ///< as ALSA lists it
constexpr const char* legacyCardName = "groovecan mixer";   ///< the same, on firmware from before the rename to Twonk
constexpr const char* deviceName = "hw:CARD=mixer";   ///< the card itself: no dmix in between
constexpr unsigned int periodFrames = 128;
constexpr std::size_t blockFrames = 8192;             ///< the longest engine block

std::int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// @brief Whether the mixer is plugged in, without opening any card.
bool cardPresent()
{
    std::FILE* f = std::fopen("/proc/asound/cards", "r");
    if (!f) return false;
    char line[256];
    bool found = false;
    while (!found && std::fgets(line, sizeof line, f)) found = std::strstr(line, cardName) != nullptr || std::strstr(line, legacyCardName) != nullptr;
    std::fclose(f);
    return found;
}
}  // namespace

struct MixerLink::Impl {
    AsrcStream<channels> in{0.48};       ///< mixer -> engine (44.1 up to 48 kHz)
    AsrcStream<channels> out{0.4594};    ///< engine -> mixer (48 down to 44.1 kHz)
    std::vector<float> pulled = std::vector<float>(blockFrames * channels);
    std::array<std::vector<float>, channels> split;

    std::atomic<unsigned int> engineRate{0}, cardRate{0};
    std::atomic<bool> running{false};    ///< the card is open: the streams run
    std::atomic<std::int64_t> lastIn{0}, lastOut{0};

    ma_context context{};
    ma_device capture{}, playback{};
    bool contextReady = false, captureReady = false, playbackReady = false;

    std::mutex mutex;
    std::condition_variable wake;
    bool quit = false;
    bool saidNo = false;   ///< its failure to open has been logged, until it goes
    std::thread thread;

    static void captured(ma_device* device, void*, const void* input, ma_uint32 frames)
    {
        REALTIME_ONCE(realtime::inputPriority - 1, "mixer input callback");
        auto* self = static_cast<Impl*>(device->pUserData);
        self->in.push(static_cast<const float*>(input), frames);
        self->lastIn.store(nowMs(), std::memory_order_relaxed);
    }
    static void played(ma_device* device, void* output, const void*, ma_uint32 frames)
    {
        REALTIME_ONCE(realtime::inputPriority - 1, "mixer output callback");
        auto* self = static_cast<Impl*>(device->pUserData);
        const double card = device->sampleRate, engine = self->engineRate.load(std::memory_order_relaxed);
        self->out.pull(static_cast<float*>(output), frames, engine / card, frames / card);
        self->lastOut.store(nowMs(), std::memory_order_relaxed);
    }

    bool open()
    {
        if (!contextReady) {
            const ma_backend backends[] = {ma_backend_alsa};
            ma_context_config config = ma_context_config_init();
            contextReady = ma_context_init(backends, 1, &config, &context) == MA_SUCCESS;
            if (!contextReady) return false;
        }
        ma_device_id id{};
        std::snprintf(id.alsa, sizeof id.alsa, "%s", deviceName);
        const auto base = [&](ma_device_type type, ma_uint32 periods) {
            ma_device_config c = ma_device_config_init(type);
            c.sampleRate = 0;   // the card's own: the streams convert, not miniaudio
            c.periodSizeInFrames = periodFrames;
            c.periods = periods;
            c.performanceProfile = ma_performance_profile_low_latency;
            c.pUserData = this;
            return c;
        };
        ma_device_config ic = base(ma_device_type_capture, 4);
        ic.capture.pDeviceID = &id;
        ic.capture.format = ma_format_f32;
        ic.capture.channels = 0;   // the card's own
        ic.capture.shareMode = ma_share_mode_exclusive;
        ic.dataCallback = &Impl::captured;
        ma_device_config oc = base(ma_device_type_playback, 4);
        oc.playback.pDeviceID = &id;
        oc.playback.format = ma_format_f32;
        oc.playback.channels = 0;
        oc.playback.shareMode = ma_share_mode_exclusive;
        oc.dataCallback = &Impl::played;
        captureReady = ma_device_init(&context, &ic, &capture) == MA_SUCCESS;
        playbackReady = captureReady && ma_device_init(&context, &oc, &playback) == MA_SUCCESS;
        if (!playbackReady || capture.capture.channels != channels || playback.playback.channels != channels ||
            capture.sampleRate != playback.sampleRate) {
            close();
            return false;
        }
        cardRate.store(capture.sampleRate, std::memory_order_relaxed);
        in.restart();
        out.restart();
        const std::int64_t now = nowMs();
        lastIn.store(now, std::memory_order_relaxed);
        lastOut.store(now, std::memory_order_relaxed);
        if (ma_device_start(&capture) != MA_SUCCESS || ma_device_start(&playback) != MA_SUCCESS) {
            close();
            return false;
        }
        running.store(true, std::memory_order_release);
        std::printf("mixer: linked, %u Hz, %d channels each way\n", capture.sampleRate, channels);
        return true;
    }

    void close()
    {
        const bool was = running.exchange(false);
        if (playbackReady) ma_device_uninit(&playback);
        if (captureReady) ma_device_uninit(&capture);
        playbackReady = captureReady = false;
        if (was) std::printf("mixer: closed\n");
    }

    /// @brief The watcher: opens the card when it is there, closes it when it has gone or stalled.
    void watch()
    {
        unsigned int openedFor = 0;
        std::int64_t nextTry = 0, nextLog = 0;
        unsigned drySeen = 0, overSeen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait_for(lock, std::chrono::milliseconds(500), [this] { return quit; });
                if (quit) break;
            }
            const std::int64_t now = nowMs();
            const unsigned int rate = engineRate.load(std::memory_order_relaxed);
            const bool present = cardPresent();
            if (!present) saidNo = false;
            if (running.load(std::memory_order_relaxed)) {
                const bool stalled = now - lastIn.load(std::memory_order_relaxed) > 1500 || now - lastOut.load(std::memory_order_relaxed) > 1500;
                if (!present || stalled || rate != openedFor) {
                    if (present && stalled) std::fprintf(stderr, "mixer: the card stopped - opening it again\n");
                    close();
                    nextTry = now + 1000;
                    continue;
                }
                const unsigned dry = in.dry.load(std::memory_order_relaxed) + out.dry.load(std::memory_order_relaxed);
                const unsigned over = in.over.load(std::memory_order_relaxed) + out.over.load(std::memory_order_relaxed);
                if ((dry != drySeen || over != overSeen) && now > nextLog) {
                    std::fprintf(stderr, "mixer: gaps: in %u dry %u late, out %u dry %u late\n", in.dry.load(), in.over.load(), out.dry.load(), out.over.load());
                    drySeen = dry, overSeen = over;
                    nextLog = now + 10000;
                }
            } else if (present && rate > 0 && now >= nextTry) {
                nextTry = now + 3000;
                if (open()) {
                    openedFor = rate;
                } else if (!saidNo) {
                    saidNo = true;
                    std::fprintf(stderr, "mixer: the card would not open (in use?); trying again\n");
                }
            }
        }
        close();
        if (contextReady) ma_context_uninit(&context);
        contextReady = false;
    }
};

MixerLink::MixerLink() : impl(std::make_unique<Impl>())
{
    for (auto& s : impl->split) s.assign(blockFrames, 0.0f);
}

MixerLink::~MixerLink() { stop(); }

bool MixerLink::isMixerCard(const char* name) { return std::strstr(name, cardName) != nullptr || std::strstr(name, legacyCardName) != nullptr; }

void MixerLink::setEngineRate(unsigned int rate)
{
    impl->engineRate.store(rate, std::memory_order_relaxed);
    if (rate > 0 && !impl->thread.joinable()) impl->thread = std::thread([this] { impl->watch(); });
}

void MixerLink::stop()
{
    if (!impl->thread.joinable()) return;
    {
        const std::lock_guard<std::mutex> lock(impl->mutex);
        impl->quit = true;
    }
    impl->wake.notify_all();
    impl->thread.join();
    impl->quit = false;
}

bool MixerLink::linked() const { return impl->running.load(std::memory_order_acquire); }

std::string MixerLink::status() const
{
    if (!linked()) return {};
    const double card = impl->cardRate.load(std::memory_order_relaxed), engine = std::max(1u, impl->engineRate.load(std::memory_order_relaxed));
    // the drift: how much faster the mixer's clock runs than the two nominal rates say
    const double ppm = (static_cast<double>(impl->in.rate.load(std::memory_order_relaxed)) * engine / std::max(1.0, card) - 1.0) * 1e6;
    char text[160];
    std::snprintf(text, sizeof text, "LINKED, %.0f Hz   CLOCK %+.0f ppm   IN HAND %.1f / %.1f ms   GAPS %u / %u", card, ppm,
                  1000.0 * static_cast<double>(impl->in.level.load(std::memory_order_relaxed)) / std::max(1.0, card),
                  1000.0 * static_cast<double>(impl->out.level.load(std::memory_order_relaxed)) / engine,
                  impl->in.dry.load() + impl->in.over.load(), impl->out.dry.load() + impl->out.over.load());
    return text;
}

bool MixerLink::pull(unsigned int frames)
{
    if (!linked()) return false;
    frames = std::min<unsigned int>(frames, blockFrames);
    const double card = impl->cardRate.load(std::memory_order_relaxed), engine = std::max(1u, impl->engineRate.load(std::memory_order_relaxed));
    impl->in.pull(impl->pulled.data(), frames, card / engine, frames / engine);
    for (int c = 0; c < channels; ++c) {
        float* to = impl->split[static_cast<std::size_t>(c)].data();
        const float* from = impl->pulled.data() + c;
        for (unsigned int i = 0; i < frames; ++i) to[i] = from[static_cast<std::size_t>(i) * channels];
    }
    return true;
}

const float* MixerLink::input(int channel) const { return impl->split[static_cast<std::size_t>(std::clamp(channel, 0, channels - 1))].data(); }

void MixerLink::push(const float* interleaved, unsigned int frames)
{
    if (linked()) impl->out.push(interleaved, frames);
}
