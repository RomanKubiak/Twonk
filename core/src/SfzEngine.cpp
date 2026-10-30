#include "SfzEngine.hpp"

#include "SpscQueue.hpp"

#include "liquidsfz.hh"

#include <array>
#include <cstddef>
#include <vector>

/// @file SfzEngine.cpp
/// @brief Per-slot liquidsfz synths with a lock-free hot-swap handoff, mixed into the engine output.

namespace {
constexpr std::size_t scratchFrames = 8192;  ///< Pre-allocated scratch, grown only if ever exceeded.

/// @brief A loaded instrument waiting to be installed into a slot by the audio thread.
struct Pending {
    int slot = 0;                       ///< Target slot.
    LiquidSFZ::Synth* synth = nullptr;  ///< Ownership transfers to the audio thread.
};
}  // namespace

/// @brief Opaque state: the active per-slot synths plus the swap/retire queues and render scratch.
///
/// @ref active is owned by the audio thread (it installs and reads the pointers). The control thread
/// loads a new synth, hands it over through @ref pending, and reclaims the displaced ones from
/// @ref retired - so neither thread deletes an instrument the other might be using.
struct SfzEngine::Impl {
    std::array<LiquidSFZ::Synth*, slotCount> active{};  ///< Active instruments (audio-thread owned).
    SpscQueue<Pending, 64> pending;                     ///< control -> audio: install this synth.
    SpscQueue<LiquidSFZ::Synth*, 128> retired;          ///< audio -> control: delete this synth.
    std::vector<float> left = std::vector<float>(scratchFrames);   ///< process() left scratch.
    std::vector<float> right = std::vector<float>(scratchFrames);  ///< process() right scratch.

    /// @brief Install any queued instruments, retiring the ones they replace. Audio thread.
    void installPending()
    {
        Pending p;
        while (pending.pop(p)) {
            if (p.slot < 0 || p.slot >= slotCount) {
                retired.push(p.synth);
                continue;
            }
            LiquidSFZ::Synth* old = active[static_cast<std::size_t>(p.slot)];
            active[static_cast<std::size_t>(p.slot)] = p.synth;
            if (old)
                retired.push(old);  // reclaimed and deleted by the control thread
        }
    }
};

SfzEngine::SfzEngine() : impl(std::make_unique<Impl>()) {}

SfzEngine::~SfzEngine()
{
    // The device is stopped before members are destroyed, so the audio thread is gone: free all.
    for (LiquidSFZ::Synth* synth : impl->active)
        delete synth;
    Pending p;
    while (impl->pending.pop(p))
        delete p.synth;
    LiquidSFZ::Synth* dead = nullptr;
    while (impl->retired.pop(dead))
        delete dead;
}

void SfzEngine::setOutputSampleRate(unsigned int rate)
{
    if (rate != 0)
        outputSampleRate = rate;
}

bool SfzEngine::loadInstrument(int slot, const std::string& sfzPath)
{
    // Reclaim instruments the audio thread has handed back.
    LiquidSFZ::Synth* dead = nullptr;
    while (impl->retired.pop(dead))
        delete dead;

    if (slot < 0 || slot >= slotCount)
        return false;

    auto* synth = new LiquidSFZ::Synth();
    synth->set_sample_rate(outputSampleRate);
    synth->set_live_mode(true);  // preload so the audio thread's process() never touches the disk
    if (!synth->load(sfzPath)) {
        delete synth;
        return false;
    }
    if (!impl->pending.push(Pending{slot, synth})) {  // queue full (many loads before a callback)
        delete synth;
        return false;
    }
    return true;
}

void SfzEngine::applyPendingLoads()
{
    impl->installPending();
}

void SfzEngine::noteOn(int slot, int key, int velocity)
{
    if (slot >= 0 && slot < slotCount)
        if (LiquidSFZ::Synth* synth = impl->active[static_cast<std::size_t>(slot)])
            synth->add_event_note_on(0, 0, key, velocity);
}

void SfzEngine::noteOff(int slot, int key)
{
    if (slot >= 0 && slot < slotCount)
        if (LiquidSFZ::Synth* synth = impl->active[static_cast<std::size_t>(slot)])
            synth->add_event_note_off(0, 0, key);
}

void SfzEngine::render(float* output, unsigned int frameCount, unsigned int channels)
{
    impl->installPending();  // swap in any newly loaded instruments at this callback boundary

    if (impl->left.size() < frameCount) {
        impl->left.resize(frameCount);
        impl->right.resize(frameCount);
    }
    float* outs[2] = {impl->left.data(), impl->right.data()};

    for (LiquidSFZ::Synth* synth : impl->active) {
        if (!synth)
            continue;
        synth->process(outs, frameCount);
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            float* out = output + static_cast<std::size_t>(frame) * channels;
            out[0] += impl->left[frame];
            if (channels > 1)
                out[1] += impl->right[frame];
        }
    }
}
