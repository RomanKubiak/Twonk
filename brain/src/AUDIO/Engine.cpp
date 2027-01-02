#include "Engine.hpp"

#include "ROLL/NoteSampler.hpp"
#include "SAMPLER/CcLocks.hpp"
#include "CELLS/CellRack.hpp"
#include "MasterTap.hpp"
#include "CORE/Realtime.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "MIXER/Effects.hpp"
#include "MIDI/MidiNames.hpp"
#include "MIXER/MixerLink.hpp"
#include "DRUMS/DrumSynth.hpp"
#include "DRUMS/Sequencer.hpp"
#include "ACID/TB303/Tb303.hpp"

static_assert(Engine::tb303Count == ChannelMixer::tb303Tracks, "each 303 has its mixer track");
#include "SAMPLER/SfzEngine.hpp"
#include "CORE/SpscQueue.hpp"

#include "miniaudio.h"
#include "RtMidi.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <utility>

#include <semaphore.h>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

/// @file Engine.cpp
/// @brief Audio callback, lock-free trigger queue and sample clock.

namespace {

/// @brief A trigger crossing from the control thread to the audio thread through the queue.
struct NoteEvent {
    enum class Type { on, off, cc, bend, drum, modOn, modOff, drumLock, ccLock, ccFree };  ///< Note on/off, CC or pitch bend for an SFZ slot, or a drum synth hit.
    Type type = Type::on;                   ///< What this event does.
    int slot = 0;                           ///< SFZ slot (= track), or drum synth voice.
    int key = 0;                            ///< MIDI key, CC number, or the 14-bit bend value.
    int value = 0;                          ///< Velocity or CC value.
    std::uint64_t at = 0;                   ///< The frame it plays on (the sample clock); 0 or past: at once.
    std::uint32_t order = 0;                ///< Pushed order, to keep a step's controllers before its note.
    DrumSynth::Hit hit{};                   ///< What a drum synth hit plays.
    float amount = 0.0f;                    ///< Depth of an input modulation start, or a drum lock's value.
    std::uint32_t frames = 0;               ///< How long a lock holds; a controller's: its number, for both its ends.
};

/// @brief The audio period asked for: TWONK_PERIOD frames, or 128.
/// @brief The period: the one chosen in CONFIG, else TWONK_PERIOD, else 128 frames.
ma_uint32 choosePeriod(ma_uint32 chosen)
{
    if (chosen >= 16 && chosen <= 4096) return chosen;
    const char* e = std::getenv("TWONK_PERIOD");
    const int n = e ? std::atoi(e) : 0;
    return static_cast<ma_uint32>(n >= 32 && n <= 4096 ? n : 128);
}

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
    static constexpr int count = 16;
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
    NoteSampler clipSampler;                                      ///< the ARRANGE page's sound files
    NoteSampler noteSampler;                                      ///< the sounds linked to the roll's notes
    Looper looper;                                                ///< the LOOP page
    ModEngine mods;                                               ///< the MOD page's LFOs and envelopes
    std::array<Drone, Engine::droneCount> drones;                 ///< the DRONE page's grain synth
    Swarmatron swarm;                                             ///< and its SWARM synth
    // these four are cells: processes of their own, here their stand-ins (SynthCell.hpp)
    /// @brief The ACID page's synths that come and go: up to synths::each of a kind, a cell each while it is on.
    template <class C, class Make> static std::array<std::unique_ptr<C>, synths::each> bank(const char* what, Make make)
    {
        std::array<std::unique_ptr<C>, synths::each> all;
        for (std::size_t i = 0; i < all.size(); ++i) all[i] = make(std::string("ACID ") + what + (i > 0 ? " " + std::to_string(i + 1) : ""));
        return all;
    }
    template <class S> static std::array<std::unique_ptr<SynthCell<S>>, synths::each> bank(const char* program, std::size_t extraBytes = 0)
    {
        return bank<SynthCell<S>>(program, [program, extraBytes](std::string slot) { return std::make_unique<SynthCell<S>>(program, std::move(slot), extraBytes); });
    }
    std::array<std::unique_ptr<ProOneCell>, synths::each> proOnes = bank<ProOneCell>("pro-one", [](std::string slot) { return std::make_unique<ProOneCell>(std::move(slot)); });
    Mc202 mc202;                                                  ///< and its MC-202
    Additive partials;                                            ///< the DRONE page's PARTIALS
    std::array<std::unique_ptr<SynthCell<Wasp>>, synths::each> wasps = bank<Wasp>("wasp");
    std::array<std::unique_ptr<SynthCell<Pif>>, synths::each> pifs = bank<Pif>("pif");
    std::array<std::unique_ptr<SynthCell<Laika>>, synths::each> laikas = bank<Laika>("laika");
    std::array<std::unique_ptr<SynthCell<Lama>>, synths::each> lamas = bank<Lama>("lama");
    std::array<std::unique_ptr<SynthCell<Vcs3>>, synths::each> vcs3s = bank<Vcs3>("vcs3");
    std::array<std::unique_ptr<SynthCell<Mangler>>, synths::each> manglers = bank<Mangler>("mangler", sizeof(Mangler::View));
    std::array<std::unique_ptr<SynthCell<Avr>>, synths::each> avrs = bank<Avr>("avr", sizeof(Avr::View));
    std::array<InstrumentCell*, synths::poly * synths::each> comers{};   ///< all of those, by kind and index
    std::array<int, synths::poly * synths::each> comerTracks{};
    SlicerCell slicerCell;                                        ///< the LOOP page's SLICER
    Slicer slicer{slicerCell};                                    ///< ... its kit
    std::atomic<CellRack*> cells{nullptr};                        ///< runs the POLY page's synth
    std::array<std::atomic<bool>, e99::outs> rackOuts{};           ///< the 99€ rack's outputs in use
    CellRack* blockCells = nullptr;                               ///< ... this block (the audio thread's)
    std::array<std::atomic<MasterTap*>, 4> taps{};                ///< readers of the master
    /// The master, made here and then put on the outputs (MAIN, HEADPHONES) with the direct ones.
    std::vector<float> mainMix = std::vector<float>(65536 * 2, 0.0f);
    std::atomic<int> mainPair{0}, phonesPair{0};
    Impl()
    {
        for (auto& g : outGain) g.store(1.0f);
        outGainNow.fill(1.0f);
        for (int k = 0; k < synths::poly; ++k)
            for (std::size_t i = 0; i < synths::each; ++i) {
                const std::size_t at = static_cast<std::size_t>(k) * synths::each + i;
                comers[at] = k == synths::proOne ? static_cast<InstrumentCell*>(proOnes[i].get()) : k == synths::wasp ? static_cast<InstrumentCell*>(wasps[i].get())
                           : k == synths::pif ? static_cast<InstrumentCell*>(pifs[i].get()) : k == synths::laika ? static_cast<InstrumentCell*>(laikas[i].get())
                           : k == synths::lama ? static_cast<InstrumentCell*>(lamas[i].get()) : k == synths::vcs3 ? static_cast<InstrumentCell*>(vcs3s[i].get()) : k == synths::mangler ? static_cast<InstrumentCell*>(manglers[i].get()) : static_cast<InstrumentCell*>(avrs[i].get());
                comerTracks[at] = ChannelMixer::synthTrack(k, static_cast<int>(i));
            }
    }
    std::array<std::atomic<float>, ChannelMixer::maxOutputs> outPeak{};   ///< each output's level, falling
    std::array<std::atomic<float>, ChannelMixer::maxOutputs> outGain{};   ///< each output's fader (set to 1 at start)
    std::array<float, ChannelMixer::maxOutputs> outGainNow{};              ///< ... ramped across the block
    /// @brief The drones on a core of their own: the callback wakes it once the block's input and
    ///        modulation are in, renders everything else meanwhile, and takes the drones' blocks
    ///        where they are mixed - in parallel, so no latency is added. SCHED_FIFO just under
    ///        the callback. Without the thread (it failed to start) the callback renders them.
    struct DroneWorker {
        std::array<Drone, Engine::droneCount>* drones = nullptr;
        std::array<std::vector<float>, Engine::droneCount> left, right;
        std::array<bool, Engine::droneCount> sounding{};
        // this block's job, written by the callback before it posts
        unsigned int frames = 0;
        double beat = 0.0, beatsPerFrame = 0.0;
        bool running = false;
        const float* inL = nullptr;
        const float* inR = nullptr;
        sem_t wake{};
        std::atomic<bool> busy{false}, quit{false}, ready{false};
        std::thread thread;
        void start(std::array<Drone, Engine::droneCount>& d)
        {
            drones = &d;
            for (int i = 0; i < Engine::droneCount; ++i) {
                left[static_cast<std::size_t>(i)].assign(8192, 0.0f);
                right[static_cast<std::size_t>(i)].assign(8192, 0.0f);
            }
            if (sem_init(&wake, 0, 0) != 0) return;
            try {
                thread = std::thread([this] { run(); });
            } catch (...) {
                sem_destroy(&wake);
                return;
            }
            pthread_setname_np(thread.native_handle(), "drones");
            ready.store(true, std::memory_order_release);
        }
        ~DroneWorker()
        {
            if (!ready.load()) return;
            quit.store(true);
            sem_post(&wake);
            thread.join();
            sem_destroy(&wake);
        }
        void renderAll()
        {
            for (int i = 0; i < Engine::droneCount; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);
                sounding[k] = (*drones)[k].render(left[k].data(), right[k].data(), frames, beat, beatsPerFrame, running, inL, inR);
            }
        }
        void run()
        {
            realtime::promote(realtime::audioPriority - 2, "drone thread");
            flushDenormals();
            for (;;) {
                while (sem_wait(&wake) != 0) {}   // EINTR: again
                if (quit.load(std::memory_order_acquire)) return;
                renderAll();
                busy.store(false, std::memory_order_release);
            }
        }
        /// @brief The callback: start this block's drones (on the thread, or here without one).
        void kick(unsigned int n, double b, double bpf, bool run, const float* l, const float* r)
        {
            frames = std::min<unsigned int>(n, static_cast<unsigned int>(left[0].size()));
            beat = b, beatsPerFrame = bpf, running = run, inL = l, inR = r;
            if (!ready.load(std::memory_order_acquire)) {
                renderAll();
                return;
            }
            busy.store(true, std::memory_order_release);
            sem_post(&wake);
        }
        /// @brief The callback: wait for them (they have usually long finished).
        void join()
        {
            while (busy.load(std::memory_order_acquire)) {
#if defined(__aarch64__)
                asm volatile("yield");
#elif defined(__x86_64__)
                __builtin_ia32_pause();
#endif
            }
        }
    } droneWorker;
    double blockBeat = 0.0, blockBeatsPerFrame = 0.0;             ///< this block's place on the transport
    bool blockRunning = false;
    ChipRack chips;                                               ///< the CHIP page's slots
    arcade::Synth sfx;                                            ///< the strip's GAME, its sounds
    std::vector<float> loopLeft = std::vector<float>(8192);      ///< a rack's block
    std::vector<float> loopRight = std::vector<float>(8192);
    std::vector<float> tb303Left = std::vector<float>(8192);      ///< ... as its strip's left and right
    std::vector<float> tb303Right = std::vector<float>(8192);
    std::vector<float> tb303Input = std::vector<float>(8192);     ///< the input, mono, for FILTER IN
    ChannelMixer mixer;                     ///< Inserts, faders, sends and buses of every track.
    SpscQueue<NoteEvent, 4096> events;      ///< Control thread -> audio thread triggers.
    /// @brief Events waiting on the audio thread for their frame: the sequencer schedules a
    ///        window ahead, each step on the sample it falls on.
    std::array<NoteEvent, 4096> pending{};
    std::size_t pendingCount = 0;           ///< Used entries of @ref pending.
    std::array<NoteEvent, 4096> due{};      ///< Scratch: pending events falling due this block.
    CcLocks<Sequencer::samplerCapacity> ccLocks;   ///< The sampler's controllers, with the parameter locks.
    std::atomic<std::uint64_t> frames{0};   ///< Sample clock: frames rendered since start.
    std::atomic<std::uint32_t> pushed{0};   ///< Events pushed, for their order.
    std::atomic<std::uint32_t> late{0};     ///< Events that came after their frame was rendered: the lookahead too short.
    std::atomic<std::uint32_t> lateFrames{0};   ///< ...and the most frames one was late by
    TransportLine line;                     ///< The transport, for the 303s and the looper.
    /// @brief The sample clock against the steady clock: seconds at frame 0 (smoothed over the
    ///        callbacks' wake-up jitter), and how long a rendered frame takes to be heard.
    std::atomic<double> clockOffset{0.0};
    std::atomic<double> outputLatency{0.0};
    bool clockOffsetSet = false;            ///< audio thread
    void push(NoteEvent e)
    {
        e.order = pushed.fetch_add(1, std::memory_order_relaxed);
        events.push(e);
    }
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
    std::atomic<unsigned> inputLinks{0xFFFFu};   ///< linked input pairs: stereo strips (all, to start)
    MixerLink link;                              ///< the twonk mixer's sixteen channels each way
    std::vector<float> linkOut = std::vector<float>(8192 * MixerLink::channels, 0.0f);   ///< this block's, to it
    std::atomic<int> mixerMaster{-1};            ///< its pair the master goes to as well
    LoudnessMeter inputLoudness;            ///< Loudness of the input.
    std::vector<ma_device_info> playbackInfos;  ///< Last enumerated playback devices (stable ids).
    Engine::Config requested;               ///< Config the stream was opened with (for reopen).
    ma_uint32 period = 0;                   ///< the period chosen in CONFIG (0: the default)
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
    std::string playbackCard;   ///< the card playing, by its listed name: its input is the one opened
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
    REALTIME_ONCE(realtime::audioPriority, "audio callback");
    (void)input;
    auto* impl = static_cast<Impl*>(device->pUserData);

    flushDenormals();
    impl->stages.start();
    impl->sfz.applyPendingLoads();  // swap in new SFZ instruments before routing this block's notes

    // Immediate events play at the block start; delayed ones join the pending list. liquidsfz
    // needs each slot's events in time order, so the immediate ones go first, then the pending
    // ones that fall due in this block, sorted by their frame offset.
    // the sample clock against the steady clock, for the MIDI that goes with this audio
    const std::uint64_t blockStart = impl->frames.load(std::memory_order_relaxed);
    {
        const double rate = static_cast<double>(device->sampleRate);
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const double offset = seconds - static_cast<double>(blockStart) / rate;
        if (!impl->clockOffsetSet) {
            impl->clockOffset.store(offset, std::memory_order_relaxed);
            impl->clockOffsetSet = true;
        } else {   // slowly: the callbacks wake late by a little, now and then by more
            const double was = impl->clockOffset.load(std::memory_order_relaxed);
            impl->clockOffset.store(was + 0.01 * (offset - was), std::memory_order_relaxed);
        }
    }
    // Events whose frame has come (or that have none) play at the block start; the others wait
    // for theirs. liquidsfz needs each slot's events in time order, so the ones falling due in
    // this block are sorted by frame - and, on one frame, by the order they were pushed in.
    NoteEvent event;
    while (impl->events.pop(event)) {
        if (event.at != 0 && event.at < blockStart) {   // asked for a frame already gone: count it
            impl->late.fetch_add(1, std::memory_order_relaxed);
            const auto by = static_cast<std::uint32_t>(std::min<std::uint64_t>(blockStart - event.at, 0xFFFFFFFFu));
            if (by > impl->lateFrames.load(std::memory_order_relaxed)) impl->lateFrames.store(by, std::memory_order_relaxed);
        }
        if (event.at <= blockStart || impl->pendingCount == impl->pending.size())
            impl->dispatch(event, 0);
        else
            impl->pending[impl->pendingCount++] = event;
    }
    std::array<NoteEvent, 4096>& due = impl->due;
    std::size_t dueCount = 0;
    const std::uint64_t blockEnd = blockStart + frameCount;
    for (std::size_t i = 0; i < impl->pendingCount;) {
        NoteEvent& p = impl->pending[i];
        if (p.at < blockEnd) {
            due[dueCount++] = p;
            p = impl->pending[--impl->pendingCount];  // swap-remove; order is restored below
        } else {
            ++i;
        }
    }
    std::sort(due.begin(), due.begin() + static_cast<std::ptrdiff_t>(dueCount),
              [](const NoteEvent& a, const NoteEvent& b) { return a.at != b.at ? a.at < b.at : static_cast<std::int32_t>(a.order - b.order) < 0; });
    for (std::size_t i = 0; i < dueCount; ++i)
        impl->dispatch(due[i], due[i].at > blockStart ? static_cast<unsigned int>(due[i].at - blockStart) : 0u);

    // everything is mixed to a stereo master here; the end of the block puts it on the outputs
    float* deviceOut = static_cast<float*>(output);
    const ma_uint32 deviceChannels = device->playback.channels;
    frameCount = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->mainMix.size() / 2));
    float* out = impl->mainMix.data();
    const ma_uint32 channels = 2;
    std::fill_n(out, static_cast<std::size_t>(frameCount) * 2, 0.0f);
    StageClock& clock = impl->stages;
    clock.lap(0);  // events
    {   // the looper's source, when it is a strip of the mixer: kept as the tracks pass
        const int code = impl->looper.sourceCode();
        impl->mixer.setCapture(code >= Looper::stripBase ? code - Looper::stripBase : -1);
    }
    impl->mixer.beginBlock(frameCount);
    std::int64_t cellDeadline = 0;   // when the instrument cells must be done, as the inserts' (CellRack::syncShare)
    // the core's LFOs and envelopes for this block, on the transport's beat, and their routes
    // into the effect slots that run below
    {
        const TransportLine::Snapshot ln = impl->line.read();
        const double rate = std::max(1.0, static_cast<double>(device->sampleRate));
        const double beatNow = ln.tickAt(static_cast<std::int64_t>(blockStart)) / TransportLine::ppqn;
        impl->blockBeat = beatNow;
        impl->blockBeatsPerFrame = std::max(20.0, ln.bpm) / 60.0 / rate;
        impl->blockRunning = ln.running;
        fx::Timing timing;   // the effects that keep time, and the cells
        timing.beat = beatNow;
        timing.beatsPerFrame = impl->blockBeatsPerFrame;
        timing.bpm = std::max(20.0, ln.bpm);
        timing.frame = static_cast<std::uint64_t>(blockStart);
        timing.running = ln.running;
        {
            timespec now{};
            clock_gettime(CLOCK_MONOTONIC, &now);   // the deadline of the cells waited for counts from here
            timing.startNs = static_cast<std::int64_t>(now.tv_sec) * 1000000000 + now.tv_nsec;
        }
        fx::setTransport(timing);
        // the instruments that are cells start on this block now, each on a core of its own, while
        // the rest is rendered here; their sound is taken with the synths, below
        {
            cell::Transport t{};
            t.beat = beatNow;
            t.beatsPerFrame = impl->blockBeatsPerFrame;
            t.tempo = timing.bpm;
            t.frame = timing.frame;
            t.beatsPerBar = t.beatUnit = 4;
            t.flags = ln.running ? cell::transportRunning : 0u;
            for (InstrumentCell* synth : impl->comers) synth->begin(frameCount, t);
            impl->slicerCell.begin(frameCount, t);
            impl->drums.begin(frameCount, t);   // the drum voices, each its model's cell, the hits at their frames
            cellDeadline = timing.startNs + static_cast<std::int64_t>(frameCount / rate * CellRack::syncShare * 1e9);
        }
        impl->blockCells = impl->cells.load(std::memory_order_acquire);
        impl->mods.process(frameCount, beatNow, impl->blockBeatsPerFrame, ln.running);
        for (const ModEngine::Route& r : impl->mods.route) {
            const int source = r.source.load(std::memory_order_relaxed), slot = r.slot.load(std::memory_order_relaxed);
            if (source < 0 || source >= ModEngine::sourceCount || slot < 0) continue;
            if (slot >= CellRack::polySlot(0)) {   // the POLY page's synths
                if (impl->blockCells && slot < CellRack::polySlot(CellRack::cellCount))
                    impl->blockCells->polyMod(slot - CellRack::polySlot(0), r.param.load(std::memory_order_relaxed), r.depth.load(std::memory_order_relaxed), impl->mods.buffer(source), frameCount);
                continue;
            }
            if (slot >= ChannelMixer::slotCount) {   // past the effect slots: a drone's values
                if (slot - ChannelMixer::slotCount < Engine::droneCount)
                    impl->drones[static_cast<std::size_t>(slot - ChannelMixer::slotCount)].setMod(r.param.load(std::memory_order_relaxed),
                                                                                                 r.depth.load(std::memory_order_relaxed), impl->mods.buffer(source));
                continue;
            }
            impl->mixer.setSlotMod(slot, r.param.load(std::memory_order_relaxed), r.depth.load(std::memory_order_relaxed), impl->mods.buffer(source));
        }
        if (impl->blockCells) {   // the POLY page's synths start with their modulation; their sound is taken with the others'
            cell::Transport t{};
            t.beat = beatNow;
            t.beatsPerFrame = impl->blockBeatsPerFrame;
            t.tempo = timing.bpm;
            t.frame = timing.frame;
            t.beatsPerBar = t.beatUnit = 4;
            t.flags = ln.running ? cell::transportRunning : 0u;
            for (int i = 0; i < CellRack::cellCount; ++i) impl->blockCells->polyBegin(i, frameCount, t, static_cast<std::uint64_t>(blockStart));
        }
    }
    // the drones start on their own core now, while the rest is rendered here
    impl->droneWorker.kick(frameCount, impl->blockBeat, impl->blockBeatsPerFrame, impl->blockRunning, impl->mixer.inputLeft(), impl->mixer.inputRight());
    clock.lap(1);  // input share
    impl->sfz.render(out, frameCount, channels);        // into miniaudio's pre-silenced buffer, through the mixer
    clock.lap(2);  // sampler (and its tracks' mixer work)
    clock.lap(3);  // (the drum synth: its cells, taken with the synths below)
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
        Tb303& tb = impl->tb303[static_cast<std::size_t>(v)];
        tb.render(impl->tb303Buffer.data(), n, impl->tb303Input.data(), blockStart);
        if (!tb.isEnabled())
            continue;   // switched off: its track (inserts, EQ, compressor) skipped too
        std::copy_n(impl->tb303Buffer.data(), n, impl->tb303Left.data());
        std::copy_n(impl->tb303Buffer.data(), n, impl->tb303Right.data());
        impl->mixer.addTrack(ChannelMixer::tb303Track(v), impl->tb303Left.data(), impl->tb303Right.data(), n, out, channels);
    }
    clock.lap(4);  // acid (the 303s)
    // the looper's racks, each through its own mixer track
    impl->noteSampler.begin(blockStart, static_cast<double>(device->sampleRate));
    impl->clipSampler.begin(blockStart, static_cast<double>(device->sampleRate));
    for (int r = 0; r < Looper::maxRacks; ++r) {
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->loopLeft.size()));
        impl->looper.render(r, impl->loopLeft.data(), impl->loopRight.data(), n);   // silence when it has nothing
        const bool notes = impl->noteSampler.render(r, impl->loopLeft.data(), impl->loopRight.data(), n);   // and what notes of the roll started
        const bool clips = impl->clipSampler.render(r, impl->loopLeft.data(), impl->loopRight.data(), n);   // and the song's files
        if (!notes && !clips && !impl->looper.rackActive(r) && impl->mixer.restsWhenSilent(ChannelMixer::loopTrack(r)))   // its effects ring out first
            continue;
        impl->mixer.addTrack(ChannelMixer::loopTrack(r), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
    }
    clock.lap(5);  // loops
    // the CHIP slots, each through its own mixer track
    for (int s = 0; s < ChipRack::slots; ++s) {
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->loopLeft.size()));
        if (impl->chips.render(s, impl->loopLeft.data(), impl->loopRight.data(), n, blockStart))
            impl->mixer.addTrack(ChannelMixer::chipTrack(s), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
    }
    {   // the strip's GAME: its sound effects
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->loopLeft.size()));
        if (impl->sfx.render(impl->loopLeft.data(), impl->loopRight.data(), static_cast<int>(n)))
            impl->mixer.addTrack(ChannelMixer::gameTrack(), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
    }
    clock.lap(6);  // chip
    // the drones, each through its mixer track, as their thread rendered them
    impl->droneWorker.join();
    for (int i = 0; i < Engine::droneCount; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        if (impl->droneWorker.sounding[k])
            impl->mixer.addTrack(ChannelMixer::droneTrack(i), impl->droneWorker.left[k].data(), impl->droneWorker.right[k].data(),
                                 impl->droneWorker.frames, out, channels);
    }
    clock.lap(7);  // drones
    // the SWARM drone through the drones' second track (eight oscillators and a ladder: here, not on the drones' core)
    {
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->loopLeft.size()));
        if (impl->swarm.render(impl->loopLeft.data(), impl->loopRight.data(), n))
            impl->mixer.addTrack(ChannelMixer::droneTrack(Engine::droneCount), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        // the drum voices, each through its drum synth track
        impl->drums.end(out, n, channels, cellDeadline);
        // the ACID page's synths that come and go, each through its own track
        for (std::size_t k = 0; k < impl->comers.size(); ++k)
            if (impl->comers[k]->end(impl->loopLeft.data(), impl->loopRight.data(), n, cellDeadline))
                impl->mixer.addTrack(impl->comerTracks[k], impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        // the MC-202 (CH-2's notes stamped with the frame they fall on)
        impl->mc202.setFrameCounter(blockStart);
        if (impl->mc202.render(impl->loopLeft.data(), impl->loopRight.data(), n))
            impl->mixer.addTrack(ChannelMixer::mc202Track(), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        if (impl->partials.render(impl->loopLeft.data(), impl->loopRight.data(), n))   // and PARTIALS
            impl->mixer.addTrack(ChannelMixer::partialsTrack(), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        if (impl->slicerCell.end(impl->loopLeft.data(), impl->loopRight.data(), n, cellDeadline))   // the LOOP page's SLICER
            impl->mixer.addTrack(ChannelMixer::slicerTrack(), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        for (int i = 0; impl->blockCells && i < CellRack::polyCount; ++i)   // the POLY page's
            if (impl->blockCells->polyEnd(i, impl->loopLeft.data(), impl->loopRight.data(), n, cellDeadline))
                impl->mixer.addTrack(ChannelMixer::synthTrack(synths::poly, i), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        for (int m = 0; impl->blockCells && m < drm::machines; ++m) {   // the drum machines, each output through its own strip
            if (!impl->blockCells->polyEnd(CellRack::polyCount + m, impl->loopLeft.data(), impl->loopRight.data(), n, cellDeadline)) continue;
            for (int o = 0; o < drm::outsOf(m); ++o) {
                const drm::Out& jack = drm::list[m].outs[o];
                const float* const left = impl->blockCells->machineOut(m, jack.left);
                const float* const right = jack.right < 0 ? left : impl->blockCells->machineOut(m, jack.right);
                if (!left || !right) continue;
                std::copy_n(left, n, impl->loopLeft.data());
                std::copy_n(right, n, impl->loopRight.data());
                impl->mixer.addTrack(ChannelMixer::machineTrack(m, o), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
            }
        }
        if (impl->blockCells && impl->blockCells->polyEnd(CellRack::rack99, impl->loopLeft.data(), impl->loopRight.data(), n, cellDeadline))
            for (int o = 0; o < e99::outs; ++o) {   // the 99€ page's modular rack, the same
                const float* const left = impl->blockCells->rackOut(2 * o);
                const float* const right = impl->blockCells->rackOut(2 * o + 1);
                if (!left || !right || !impl->rackOuts[static_cast<std::size_t>(o)].load(std::memory_order_relaxed)) continue;
                std::copy_n(left, n, impl->loopLeft.data());
                std::copy_n(right, n, impl->loopRight.data());
                impl->mixer.addTrack(ChannelMixer::rackTrack(o), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
            }
    }
    clock.lap(8);  // synths
    // the audio inputs: a strip per channel, or per linked pair, each through its mixer track
    {
        const int inputs = impl->mixer.inputChannels();
        const unsigned links = impl->inputLinks.load(std::memory_order_relaxed);
        const ma_uint32 n = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->loopLeft.size()));
        for (int c = 0; c < std::min(inputs, ChannelMixer::inputTracks); ++c) {
            bool stereo = false;
            if (!ChannelMixer::inputStrip(c, inputs, links, stereo)) continue;
            const float* a = impl->mixer.inputChannel(c);
            const float* b = stereo ? impl->mixer.inputChannel(c + 1) : a;
            std::copy_n(a, n, impl->loopLeft.data());
            std::copy_n(b, n, impl->loopRight.data());
            impl->mixer.addTrack(ChannelMixer::inputTrack(c), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
        }
        if (impl->link.pull(n))   // and the twonk mixer's, while it is linked
            for (int c = 0; c < MixerLink::channels; ++c) {
                impl->mixer.keepLinkInput(c, impl->link.input(c), n);
                bool stereo = false;
                if (!ChannelMixer::inputStrip(c, MixerLink::channels, links >> 8, stereo)) continue;
                std::copy_n(impl->link.input(c), n, impl->loopLeft.data());
                std::copy_n(impl->link.input(stereo ? c + 1 : c), n, impl->loopRight.data());
                impl->mixer.addTrack(ChannelMixer::mxrTrack(c), impl->loopLeft.data(), impl->loopRight.data(), n, out, channels);
            }
    }
    clock.lap(9);  // input strips
    impl->mixer.endBlock(out, frameCount, channels);    // the send buses
    clock.lap(10);  // buses
    impl->mixer.processMaster(out, frameCount, channels);
    // the looper hears the input and the output, just made, and moves its beat clock on
    {   // a strip as the source comes in where the input's does
        const bool strip = impl->looper.sourceCode() >= Looper::stripBase;
        impl->looper.capture(strip ? impl->mixer.captureLeft() : impl->mixer.inputLeft(), strip ? impl->mixer.captureRight() : impl->mixer.inputRight(),
                             strip ? impl->mixer.captureDryLeft() : impl->mixer.inputDryLeft(), strip ? impl->mixer.captureDryRight() : impl->mixer.inputDryRight(),
                             out, frameCount, channels);
    }
    impl->looper.endBlock(frameCount, blockStart);
    for (auto& t : impl->taps)   // the loop recorder, the streamer, the Bluetooth headphones
        if (MasterTap* tap = t.load(std::memory_order_acquire)) tap->push(out, frameCount, static_cast<std::int64_t>(blockStart), device->sampleRate);
    clock.lap(11);  // master
    impl->analysis.process(out, frameCount, channels);  // levels for the visualizer
    clock.lap(12);  // analysis
    impl->outputMeter.process(out, channels > 1 ? out + 1 : out, frameCount, channels);
    clock.lap(13);  // meter
    impl->outputLoudness.process(out, frameCount);
    clock.lap(14);  // loudness
    // the outputs: the master on the MAIN pair and the HEADPHONES pair, the direct outs added
    {
        const std::size_t dc = deviceChannels;
        std::fill_n(deviceOut, static_cast<std::size_t>(frameCount) * dc, 0.0f);
        const auto pairTo = [&](int pair) {
            const std::size_t l = static_cast<std::size_t>(pair) * 2;
            if (dc == 1) {
                if (pair == 0) for (ma_uint32 i = 0; i < frameCount; ++i) deviceOut[i] += 0.5f * (out[i * 2] + out[i * 2 + 1]);
                return;
            }
            if (l + 1 >= dc) return;
            for (ma_uint32 i = 0; i < frameCount; ++i) {
                deviceOut[i * dc + l] += out[i * 2];
                deviceOut[i * dc + l + 1] += out[i * 2 + 1];
            }
        };
        const int mainPair = impl->mainPair.load(std::memory_order_relaxed), phones = impl->phonesPair.load(std::memory_order_relaxed);
        pairTo(mainPair);
        if (phones >= 0 && phones != mainPair) pairTo(phones);
        if (const float* direct = impl->mixer.directOut()) {
            const std::size_t m = ChannelMixer::maxOutputs, n = std::min(m, dc);
            const ma_uint32 f = std::min<ma_uint32>(frameCount, 8192);
            for (ma_uint32 i = 0; i < f; ++i)
                for (std::size_t c = 0; c < n; ++c) deviceOut[i * dc + c] += direct[i * m + c];
        }
        // each output's fader (ramped across the block, so it does not click), then its level
        for (std::size_t c = 0; c < std::min<std::size_t>(dc, ChannelMixer::maxOutputs); ++c) {
            const float want = impl->outGain[c].load(std::memory_order_relaxed);
            float g = impl->outGainNow[c];
            const float step = frameCount > 0 ? (want - g) / static_cast<float>(frameCount) : 0.0f;
            float pk = 0.0f;
            for (ma_uint32 i = 0; i < frameCount; ++i) {
                g += step;
                float& v = deviceOut[i * dc + c];
                v *= g;
                pk = std::max(pk, std::fabs(v));
            }
            impl->outGainNow[c] = want;
            const float was = impl->outPeak[c].load(std::memory_order_relaxed);
            impl->outPeak[c].store(std::max(pk, was * 0.96f), std::memory_order_relaxed);
        }
    }
    // and to the twonk mixer: what is patched to its channels, and the master where it goes
    if (impl->link.linked()) {
        constexpr std::size_t lc = MixerLink::channels;
        static_assert(MixerLink::channels == ChannelMixer::mxrOutputs && MixerLink::channels == ChannelMixer::mxrTracks);
        const ma_uint32 f = std::min<ma_uint32>(frameCount, static_cast<ma_uint32>(impl->linkOut.size() / lc));
        if (const float* direct = impl->mixer.mxrOut()) std::copy_n(direct, f * lc, impl->linkOut.begin());
        else std::fill_n(impl->linkOut.begin(), f * lc, 0.0f);
        if (const int pair = impl->mixerMaster.load(std::memory_order_relaxed); pair >= 0 && static_cast<std::size_t>(pair) < lc / 2) {
            const std::size_t l = static_cast<std::size_t>(pair) * 2;
            for (ma_uint32 i = 0; i < f; ++i) {
                impl->linkOut[i * lc + l] += out[i * 2];
                impl->linkOut[i * lc + l + 1] += out[i * 2 + 1];
            }
        }
        impl->link.push(impl->linkOut.data(), f);
    }
    clock.framesSeen.fetch_add(frameCount, std::memory_order_relaxed);
    impl->frames.fetch_add(frameCount, std::memory_order_relaxed);
}

void Engine::Impl::captureCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount)
{
    REALTIME_ONCE(realtime::inputPriority, "audio input callback");
    (void)output;
    auto* impl = static_cast<Impl*>(device->pUserData);
    const float* in = static_cast<const float*>(input);
    const ma_uint32 channels = device->capture.channels;
    flushDenormals();
    StageClock& clock = impl->captureStages;
    clock.start();
    // the input's effects; the meters hear them, and so does the mix when the input's fader is up
    const std::size_t samples = static_cast<std::size_t>(frameCount) * channels;
    const float* raw = in;   // as it came, for the looper's GRAB DRY
    if (samples <= impl->captureScratch.size() && impl->mixer.processInput(in, impl->captureScratch.data(), frameCount, channels))
        in = impl->captureScratch.data();
    impl->mixer.pushInput(in, raw, frameCount, channels);  // for the steps that modulate their sound with it
    clock.lap(0);
    impl->inputMeter.process(in, channels > 1 ? in + 1 : in, frameCount, channels);
    clock.lap(1);
    impl->inputLoudness.process(in, frameCount);
    clock.lap(2);
    clock.framesSeen.fetch_add(frameCount, std::memory_order_relaxed);
}

static ma_result initDevice(ma_context& context, ma_device_config& config, ma_device& device);   // below

/// @brief ALSA's "default" PCM (asound.conf), by that name and nothing else. Given no id, miniaudio
///        falls back by itself to "hw:0,0" - card 0, whatever that is after the last enumeration:
///        once the mixer sat on a port of the Pi's own, it was card 0, and the engine took the
///        mixer's interface from MixerLink. A missing default must fail, so the engine's own
///        fallback (openFirstCard, which skips the mixer) picks the card.
static ma_device_id* defaultDeviceId()
{
    static ma_device_id id = [] {
        ma_device_id d{};
        std::strcpy(d.alsa, "default");
        return d;
    }();
    return &id;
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
            // the playing card's own input (by its listed name: opened exclusively, the device
            // itself goes by a generic one)
            const char* wanted = !inputName.empty() ? inputName.c_str() : !playbackCard.empty() ? playbackCard.c_str() : device.playback.name;
            if (std::strcmp(inputs[i].name, wanted) == 0) {
                id = inputs[i].id;
                found = true;
            }
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 0;   // as many as the interface has: each a strip, or a linked pair one
    config.capture.pDeviceID = found ? &id : defaultDeviceId();   // never miniaudio's own "hw:0,0"
    config.sampleRate = sampleRate;
    // the inputs are strips heard in the mix: the same short period as the output
    config.periodSizeInFrames = choosePeriod(period);
    config.periods = 3;
    config.performanceProfile = ma_performance_profile_low_latency;
    config.dataCallback = &Impl::captureCallback;
    config.pUserData = this;
    if (initDevice(context, config, capture) != MA_SUCCESS) {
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
    // by the card's listed name: opened exclusively, the device itself is "Capture Device"
    std::printf("engine: audio input -> %s (%u Hz, %u ch)\n", found ? (inputName.empty() ? playbackCard.c_str() : inputName.c_str()) : capture.capture.name,
                capture.sampleRate, capture.capture.channels);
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
        sfz.sendCc(event.slot, event.key, ccLocks.set(event.slot, event.key, event.value), frame);
        return;
    case NoteEvent::Type::ccLock:
        sfz.sendCc(event.slot, event.key, ccLocks.hold(event.slot, event.key, event.value, event.frames), frame);
        return;
    case NoteEvent::Type::ccFree:
        sfz.sendCc(event.slot, event.key, ccLocks.free(event.slot, event.key, event.frames), frame);
        return;
    case NoteEvent::Type::drumLock:
        drums.lock(event.slot, event.key, event.amount, frame, event.frames);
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
    impl->droneWorker.start(impl->drones);   // the drones' thread, waiting for the first block
    for (Tb303& tb : impl->tb303) tb.setLine(&impl->line);
    impl->looper.setLine(&impl->line);
    impl->sfz.setMixer(&impl->mixer);
    impl->drums.setMixer(&impl->mixer);
}

Engine::~Engine()
{
    stop();
}

bool Engine::start()
{
    return start(impl->requested);   // what CONFIG chose (setStreamFormat), else the defaults
}

void Engine::setStreamFormat(unsigned int sampleRate, unsigned int periodFrames)
{
    impl->requested.sampleRate = sampleRate ? sampleRate : 48000;
    impl->period = periodFrames;
    if (running) setAudioDevice(impl->audioIndex);   // reopened as it was, with the new format
}

unsigned int Engine::periodFrames() const
{
    return impl->deviceReady ? impl->device.playback.internalPeriodSizeInFrames : 0;
}

double Engine::outputLatencySeconds() const { return impl->outputLatency.load(std::memory_order_relaxed); }

/// @brief Whether a card is never the main interface: the twonk mixer's, which MixerLink runs.
static bool notMainCard(const ma_device_info& info) { return MixerLink::isMixerCard(info.name); }

/// @brief Open a device on the card itself (ALSA hw: rather than the shared dmix / dsnoop,
///        whose fixed 1024-frame periods put 64 ms between a rendered frame and the speaker),
///        and only if the card will not have that, shared.
static ma_result initDevice(ma_context& context, ma_device_config& config, ma_device& device)
{
    config.playback.shareMode = ma_share_mode_exclusive;
    config.capture.shareMode = ma_share_mode_exclusive;
    if (ma_device_init(&context, &config, &device) == MA_SUCCESS)
        return MA_SUCCESS;
    config.playback.shareMode = ma_share_mode_shared;
    config.capture.shareMode = ma_share_mode_shared;
    return ma_device_init(&context, &config, &device);
}

/// @brief Open the first hardware playback card that will take @p config, in backend order.
///
/// ALSA's "default" is card 0, and card numbers follow USB enumeration order, so after a
/// reboot card 0 can be a MIDI-only device (the odyssey board) with no PCM at all. Then
/// "default" never opens, and without this the engine would retry it for ever.
/// @param[in,out] config device config; its playback id is set to the card that opened.
/// @param[out] id storage for that id, which @p config points into.
/// @return the opened card's name, or "" if none would open.
/// @param context the miniaudio context whose cards are tried.
/// @param[out] device the device opened on that card.
static std::string openFirstCard(ma_context& context, ma_device_config& config, ma_device_id& id,
                                 ma_device& device)
{
    ma_device_info* playback = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&context, &playback, &count, nullptr, nullptr) != MA_SUCCESS)
        return {};
    for (ma_uint32 i = 0; i < count; ++i) {
        if (playback[i].id.alsa[0] != ':' || notMainCard(playback[i]))  // hardware cards only, as in audioDevices()
            continue;
        id = playback[i].id;
        config.playback.pDeviceID = &id;
        if (initDevice(context, config, device) == MA_SUCCESS)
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
    // TWONK_AUDIO=null: a device that keeps time and is heard by no one, for a headless check of what sounds
    const char* wanted = std::getenv("TWONK_AUDIO");
    ma_backend backends[] = {wanted && std::string(wanted) == "null" ? ma_backend_null : ma_backend_alsa};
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
    // a fixed, short period: 128 frames (2.7 ms at 48 kHz) three deep, unless TWONK_PERIOD
    // says otherwise - the audio thread runs SCHED_FIFO, so it is woken on time for it
    deviceConfig.periodSizeInFrames = choosePeriod(impl->period);
    deviceConfig.periods = 3;
    deviceConfig.dataCallback = &Impl::callback;
    deviceConfig.pUserData = impl.get();
    deviceConfig.playback.pDeviceID = defaultDeviceId();
    std::string fallbackCard;
    if (initDevice(impl->context, deviceConfig, impl->device) != MA_SUCCESS) {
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
    // what a rendered frame waits to be heard: the device's periods
    impl->outputLatency.store(static_cast<double>(impl->device.playback.internalPeriodSizeInFrames) *
                                  static_cast<double>(impl->device.playback.internalPeriods) /
                                  static_cast<double>(std::max<ma_uint32>(1, impl->device.sampleRate)),
                              std::memory_order_relaxed);
    impl->clockOffsetSet = false;

    activeSampleRate = impl->device.sampleRate;
    activeChannels = impl->device.playback.channels;
    impl->requested = config;
    impl->audioIndex = -1;
    impl->playbackCard = !fallbackCard.empty() ? fallbackCard : std::string(impl->device.playback.name);
    if (!fallbackCard.empty()) {  // show the card actually playing as the selected one
        const std::vector<AudioDevice> devices = audioDevices();
        for (std::size_t i = 0; i < devices.size(); ++i)
            if (devices[i].name == fallbackCard)
                impl->audioIndex = static_cast<int>(i);
    }

    // Prepare the sample engine before the callback can run.
    impl->sfz.setOutputSampleRate(activeSampleRate);
    for (Tb303& tb : impl->tb303) tb.setSampleRate(activeSampleRate);
    impl->mixer.setSampleRate(activeSampleRate);
    impl->looper.prepare(activeSampleRate);   // its ring, while the device is not running
    impl->mods.prepare(activeSampleRate);
    for (Drone& d : impl->drones) d.prepare(activeSampleRate);
    impl->swarm.prepare(activeSampleRate);
    impl->mc202.prepare(activeSampleRate);
    impl->partials.prepare(activeSampleRate);
    impl->chips.setSampleRate(activeSampleRate);
    impl->sfx.setSampleRate(static_cast<float>(activeSampleRate));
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
        impl->midiOut = std::make_unique<RtMidiOut>(RtMidi::LINUX_ALSA, "twonk");
    } catch (const RtMidiError& error) {
        std::fprintf(stderr, "engine: RtMidiOut unavailable: %s\n", error.getMessage().c_str());
    }

    running = true;
    impl->link.setEngineRate(activeSampleRate);
    std::printf("engine: audio %u Hz, %u ch (miniaudio ALSA), period %u frames x %u (%.1f ms)\n", activeSampleRate, activeChannels,
                impl->device.playback.internalPeriodSizeInFrames, impl->device.playback.internalPeriods,
                1000.0 * impl->device.playback.internalPeriodSizeInFrames * impl->device.playback.internalPeriods / std::max(1u, activeSampleRate));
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
    impl->link.stop();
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

std::uint64_t Engine::frameIn(double delaySeconds) const
{
    return delaySeconds <= 0.0 ? 0 : impl->frames.load(std::memory_order_relaxed) + delayFrames(delaySeconds, activeSampleRate);
}

void Engine::sampleNoteOn(int slot, int key, int velocity, double delaySeconds)
{
    sampleNoteOnAt(slot, key, velocity, frameIn(delaySeconds));
}

void Engine::sampleNoteOnAt(int slot, int key, int velocity, std::uint64_t frame)
{
    NoteEvent e{NoteEvent::Type::on, slot, key, velocity, frame, 0, {}, 0.0f};
    impl->push(e);
}

void Engine::sampleNoteOff(int slot, int key)
{
    impl->push(NoteEvent{NoteEvent::Type::off, slot, key, 0, 0, 0, {}, 0.0f});
}

void Engine::sampleCc(int slot, int cc, int value, std::uint64_t frame)
{
    impl->push(NoteEvent{NoteEvent::Type::cc, slot, cc, value, frame, 0, {}, 0.0f});
}

void Engine::samplePitchBend(int slot, int value, std::uint64_t frame)
{
    impl->push(NoteEvent{NoteEvent::Type::bend, slot, std::clamp(value, 0, 16383), 0, frame, 0, {}, 0.0f});
}

void Engine::drumHit(int voice, DrumSynth::Hit hit, double gateSeconds, double delaySeconds)
{
    drumHitAt(voice, hit, gateSeconds, frameIn(delaySeconds));
}

void Engine::drumHitAt(int voice, DrumSynth::Hit hit, double gateSeconds, std::uint64_t frame)
{
    hit.gate = delayFrames(gateSeconds, activeSampleRate);
    NoteEvent event;
    event.type = NoteEvent::Type::drum;
    event.slot = voice;
    event.at = frame;
    event.hit = hit;
    impl->push(event);
}

void Engine::drumLock(int voice, int param, float value, std::uint64_t frame, std::uint32_t frames)
{
    NoteEvent e;
    e.type = NoteEvent::Type::drumLock;
    e.slot = voice;
    e.key = param;
    e.amount = value;
    e.at = frame;
    e.frames = frames;
    impl->push(e);
}

void Engine::sampleLock(int slot, int cc, int value, std::uint64_t frame, std::uint32_t frames)
{
    if (slot < 0 || slot >= Sequencer::samplerCapacity || cc < 0 || cc > 127 || frames == 0) return;
    static std::uint32_t nextId = 1;   // control thread only
    NoteEvent e;
    e.type = NoteEvent::Type::ccLock;
    e.slot = slot;
    e.key = cc;
    e.value = value;
    e.at = frame;
    e.frames = nextId++;
    NoteEvent end = e;
    end.type = NoteEvent::Type::ccFree;
    end.at = (frame > 0 ? frame : impl->frames.load(std::memory_order_relaxed)) + frames;
    impl->push(e);
    impl->push(end);
}

void Engine::inputMod(int track, int mode, float depth, double lengthSeconds, std::uint64_t frame)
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
    on.at = frame;
    impl->push(on);
    NoteEvent off = on;
    off.type = NoteEvent::Type::modOff;
    const std::uint64_t start = frame > 0 ? frame : impl->frames.load(std::memory_order_relaxed);
    off.at = start + std::max<std::uint32_t>(1u, delayFrames(lengthSeconds, activeSampleRate));
    impl->push(off);
}

void Engine::setDrumParam(int voice, int param, float value)
{
    impl->drums.setParam(voice, param, value);
}

void Engine::setDrumVoiceActive(int voice, bool active)
{
    impl->drums.setVoiceActive(voice, active);
}

std::vector<InstrumentCell*> Engine::drumCells()
{
    return impl->drums.cells();
}


void Engine::setTrackTrim(int track, float gain)
{
    impl->mixer.setTrim(track, gain);
}

void Engine::setSend(int track, int bus, float gain)
{
    impl->mixer.setSend(track, bus, gain);
}

void Engine::setSendPre(int track, int bus, bool pre) { impl->mixer.setSendPre(track, bus, pre); }
void Engine::setTrackGroup(int track, int group) { impl->mixer.setTrackGroup(track, group); }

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

void Engine::setTb303Enabled(int voice, bool on)
{
    if (voice >= 0 && voice < tb303Count) impl->tb303[static_cast<std::size_t>(voice)].setEnabled(on);
}

void Engine::setTb303Window(int voice, double from, double to)
{
    if (voice >= 0 && voice < tb303Count) impl->tb303[static_cast<std::size_t>(voice)].setWindow(from, to);
}

Drone& Engine::drone(int index)
{
    return impl->drones[static_cast<std::size_t>(std::clamp(index, 0, droneCount - 1))];
}

Swarmatron& Engine::swarm()
{
    return impl->swarm;
}

void Engine::setOutputPairs(int main, int phones)
{
    impl->mainPair.store(std::clamp(main, 0, 3), std::memory_order_relaxed);
    impl->phonesPair.store(std::clamp(phones, -1, 3), std::memory_order_relaxed);
}

float Engine::outputPeak(int channel)
{
    if (channel < 0 || channel >= ChannelMixer::maxOutputs) return 0.0f;
    return impl->outPeak[static_cast<std::size_t>(channel)].load(std::memory_order_relaxed);
}

void Engine::setOutputGain(int channel, float gain)
{
    if (channel >= 0 && channel < ChannelMixer::maxOutputs)
        impl->outGain[static_cast<std::size_t>(channel)].store(std::max(0.0f, gain), std::memory_order_relaxed);
}

void Engine::setTrackOut(int track, int code) { impl->mixer.setTrackOut(track, code); }
void Engine::setBusOut(int bus, int code) { impl->mixer.setBusOut(bus, code); }

Mc202& Engine::mc202() { return impl->mc202; }
Additive& Engine::partials() { return impl->partials; }
namespace {
std::size_t synthIndex(int index) { return static_cast<std::size_t>(std::clamp(index, 0, synths::each - 1)); }
}  // namespace
SynthCell<Wasp>& Engine::wasp(int index) { return *impl->wasps[synthIndex(index)]; }
SynthCell<Pif>& Engine::pif(int index) { return *impl->pifs[synthIndex(index)]; }
SynthCell<Laika>& Engine::laika(int index) { return *impl->laikas[synthIndex(index)]; }
SynthCell<Lama>& Engine::lama(int index) { return *impl->lamas[synthIndex(index)]; }
SynthCell<Vcs3>& Engine::vcs3(int index) { return *impl->vcs3s[synthIndex(index)]; }
SynthCell<Mangler>& Engine::mangler(int index) { return *impl->manglers[synthIndex(index)]; }
SynthCell<Avr>& Engine::avr(int index) { return *impl->avrs[synthIndex(index)]; }
static_assert(CellRack::polySlot(0) == ChannelMixer::slotCount + Engine::droneCount, "the mod routes' slots: the drones, then the POLY page's synths");
void Engine::setCells(CellRack* rack) { impl->cells.store(rack, std::memory_order_release); }
SlicerCell& Engine::slicerCell() { return impl->slicerCell; }
Slicer& Engine::slicer() { return impl->slicer; }

ProOneCell& Engine::proOne(int index) { return *impl->proOnes[synthIndex(index)]; }
void Engine::setRackOut(int out, bool on) { impl->rackOuts[static_cast<std::size_t>(std::clamp(out, 0, e99::outs - 1))].store(on, std::memory_order_relaxed); }
InstrumentCell& Engine::synth(int kind, int index) { return *impl->comers[static_cast<std::size_t>(std::clamp(kind, 0, synths::poly - 1) * synths::each) + synthIndex(index)]; }

ModEngine& Engine::mods()
{
    return impl->mods;
}

NoteSampler& Engine::noteSampler() { return impl->noteSampler; }
NoteSampler& Engine::clipSampler() { return impl->clipSampler; }
unsigned Engine::stripsInUse() const { return impl->noteSampler.used | impl->clipSampler.used; }
Looper& Engine::looper()
{
    return impl->looper;
}

ChipRack& Engine::chips()
{
    return impl->chips;
}

arcade::Synth& Engine::sfx()
{
    return impl->sfx;
}

void Engine::tb303Note(int voice, int note, bool on, std::uint64_t frame)
{
    if (voice >= 0 && voice < tb303Count)
        impl->tb303[static_cast<std::size_t>(voice)].liveNote(note, on, frame);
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

external::Loop* Engine::externalLoop(int slot) { return impl->mixer.externalLoop(slot); }

void Engine::setInsertParam(int slot, int param, float value)
{
    impl->mixer.setInsertParam(slot, param, value);
}

void Engine::watchEffects(int target)
{
    impl->mixer.setWatch(target);
}

LevelMeter::Reading Engine::effectsLevel(bool post) const
{
    return running ? impl->mixer.watchLevel(post) : LevelMeter::Reading{};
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
    static constexpr const char* playback[] = {"events", "input", "sampler", "drums", "acid", "loops", "chip", "drones", "synths", "strips", "buses", "master", "analysis", "meter", "loudness"};
    static constexpr const char* captureNames[] = {"fx+ring", "meter", "loudness"};
    char ran[48];
    std::snprintf(ran, sizeof ran, " (ran 0x%x)", static_cast<unsigned>(impl->mixer.lastRun()));
    return "audio " + report(impl->stages, playback, 15) + ran + "  |  input " + report(impl->captureStages, captureNames, 3) + "  |  chips" + impl->chips.idleReport();
}

uint64_t Engine::framesRendered() const
{
    return impl->frames.load(std::memory_order_relaxed);
}

TransportLine& Engine::transportLine() { return impl->line; }

std::uint32_t Engine::takeLateEvents(std::uint32_t& mostFrames)
{
    mostFrames = impl->lateFrames.exchange(0, std::memory_order_relaxed);
    return impl->late.exchange(0, std::memory_order_relaxed);
}

std::chrono::steady_clock::time_point Engine::heardAt(double frame) const
{
    const double rate = activeSampleRate > 0 ? static_cast<double>(activeSampleRate) : 48000.0;
    const double seconds = impl->clockOffset.load(std::memory_order_relaxed) + frame / rate + impl->outputLatency.load(std::memory_order_relaxed);
    return std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(seconds)));
}

double Engine::frameHeardAt(std::chrono::steady_clock::time_point when) const
{
    const double rate = activeSampleRate > 0 ? static_cast<double>(activeSampleRate) : 48000.0;
    const double seconds = std::chrono::duration<double>(when.time_since_epoch()).count();
    return (seconds - impl->clockOffset.load(std::memory_order_relaxed) - impl->outputLatency.load(std::memory_order_relaxed)) * rate;
}

void Engine::setMasterTap(int slot, MasterTap* tap)
{
    if (slot >= 0 && slot < static_cast<int>(impl->taps.size())) impl->taps[static_cast<std::size_t>(slot)].store(tap, std::memory_order_release);
}

void Engine::setInputLinks(unsigned links) { impl->inputLinks.store(links, std::memory_order_relaxed); }
unsigned Engine::inputLinks() const { return impl->inputLinks.load(std::memory_order_relaxed); }
int Engine::inputChannels() const { return running && impl->captureReady ? impl->mixer.inputChannels() : 0; }
bool Engine::mixerLinked() const { return impl->link.linked(); }
std::string Engine::mixerStatus() const { return impl->link.status(); }
void Engine::setMixerMaster(int pair) { impl->mixerMaster.store(pair, std::memory_order_relaxed); }
bool Engine::inputStrip(int channel, bool& stereo) const
{
    if (channel >= ChannelMixer::inputTracks)   // the twonk mixer's
        return ChannelMixer::inputStrip(channel - ChannelMixer::inputTracks, running && impl->link.linked() ? MixerLink::channels : 0, inputLinks() >> 8, stereo);
    return ChannelMixer::inputStrip(channel, inputChannels(), inputLinks(), stereo);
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
        if (playback[i].id.alsa[0] != ':' || notMainCard(playback[i]))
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
    // a fixed, short period: 128 frames (2.7 ms at 48 kHz) three deep, unless TWONK_PERIOD
    // says otherwise - the audio thread runs SCHED_FIFO, so it is woken on time for it
    deviceConfig.periodSizeInFrames = choosePeriod(impl->period);
    deviceConfig.periods = 3;
    deviceConfig.dataCallback = &Impl::callback;
    deviceConfig.pUserData = impl.get();
    const bool pick = index >= 0 && index < static_cast<int>(impl->playbackInfos.size());
    deviceConfig.playback.pDeviceID = pick ? &impl->playbackInfos[index].id : nullptr;

    if (initDevice(impl->context, deviceConfig, impl->device) != MA_SUCCESS) {
        // Fall back to the default device, then to any card (never the mixer's), so audio is not
        // left dead.
        deviceConfig.playback.pDeviceID = defaultDeviceId();
        if (initDevice(impl->context, deviceConfig, impl->device) != MA_SUCCESS) {
            ma_device_id cardId{};
            if (openFirstCard(impl->context, deviceConfig, cardId, impl->device).empty()) {
                std::fprintf(stderr, "engine: setAudioDevice reopen failed\n");
                running = false;
                return false;
            }
        }
        index = -1;
    }
    impl->deviceReady = true;
    // what a rendered frame waits to be heard: the device's periods
    impl->outputLatency.store(static_cast<double>(impl->device.playback.internalPeriodSizeInFrames) *
                                  static_cast<double>(impl->device.playback.internalPeriods) /
                                  static_cast<double>(std::max<ma_uint32>(1, impl->device.sampleRate)),
                              std::memory_order_relaxed);
    impl->clockOffsetSet = false;
    activeSampleRate = impl->device.sampleRate;
    activeChannels = impl->device.playback.channels;
    impl->analysis.setSampleRate(activeSampleRate);
    impl->sfz.setOutputSampleRate(activeSampleRate);
    for (Tb303& tb : impl->tb303) tb.setSampleRate(activeSampleRate);
    impl->mixer.setSampleRate(activeSampleRate);
    impl->looper.prepare(activeSampleRate);   // its ring, while the device is not running
    impl->mods.prepare(activeSampleRate);
    for (Drone& d : impl->drones) d.prepare(activeSampleRate);
    impl->swarm.prepare(activeSampleRate);
    impl->mc202.prepare(activeSampleRate);
    impl->partials.prepare(activeSampleRate);
    impl->chips.setSampleRate(activeSampleRate);
    impl->sfx.setSampleRate(static_cast<float>(activeSampleRate));
    impl->outputMeter.setSampleRate(activeSampleRate);
    impl->outputLoudness.configure(activeSampleRate, activeChannels);

    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        std::fprintf(stderr, "engine: setAudioDevice start failed\n");
        return false;
    }
    impl->link.setEngineRate(activeSampleRate);
    impl->playbackCard = index >= 0 ? impl->playbackInfos[static_cast<std::size_t>(index)].name : std::string(impl->device.playback.name);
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
        if (inputs[i].id.alsa[0] != ':' || notMainCard(inputs[i]))  // hardware cards only, as for the outputs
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
            impl->midiOut->openPort(static_cast<unsigned int>(index), "twonk out");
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
