#include "SfzEngine.hpp"

#include "liquidsfz.hh"

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

/// @file SfzEngine.cpp
/// @brief Per-slot liquidsfz synths, mixed into the engine output.

namespace {
constexpr std::size_t scratchFrames = 8192;  ///< Pre-allocated scratch, grown only if ever exceeded.
}

/// @brief Opaque state: one liquidsfz synth per slot plus render scratch buffers.
struct SfzEngine::Impl {
    std::array<std::unique_ptr<LiquidSFZ::Synth>, slotCount> synths;  ///< Loaded instruments.
    std::array<std::atomic<bool>, slotCount> ready{};                 ///< Slot usable by the audio thread.
    std::vector<float> left = std::vector<float>(scratchFrames);      ///< process() left scratch.
    std::vector<float> right = std::vector<float>(scratchFrames);     ///< process() right scratch.
};

SfzEngine::SfzEngine() : impl(std::make_unique<Impl>())
{
    for (std::atomic<bool>& flag : impl->ready)
        flag.store(false, std::memory_order_relaxed);
}

SfzEngine::~SfzEngine() = default;

void SfzEngine::setOutputSampleRate(unsigned int rate)
{
    if (rate != 0)
        outputSampleRate = rate;
}

bool SfzEngine::loadInstrument(int slot, const std::string& sfzPath)
{
    if (slot < 0 || slot >= slotCount)
        return false;

    auto synth = std::make_unique<LiquidSFZ::Synth>();
    synth->set_sample_rate(outputSampleRate);
    synth->set_live_mode(true);  // preload so process() never touches the disk
    if (!synth->load(sfzPath))
        return false;

    impl->ready[slot].store(false, std::memory_order_release);  // stop the audio thread using the old one
    impl->synths[slot] = std::move(synth);
    impl->ready[slot].store(true, std::memory_order_release);
    return true;
}

bool SfzEngine::loaded(int slot) const
{
    return slot >= 0 && slot < slotCount && impl->ready[slot].load(std::memory_order_acquire);
}

void SfzEngine::noteOn(int slot, int key, int velocity)
{
    if (loaded(slot))
        impl->synths[slot]->add_event_note_on(0, 0, key, velocity);
}

void SfzEngine::noteOff(int slot, int key)
{
    if (loaded(slot))
        impl->synths[slot]->add_event_note_off(0, 0, key);
}

void SfzEngine::render(float* output, unsigned int frameCount, unsigned int channels)
{
    if (impl->left.size() < frameCount) {
        impl->left.resize(frameCount);
        impl->right.resize(frameCount);
    }
    float* outs[2] = {impl->left.data(), impl->right.data()};

    for (int slot = 0; slot < slotCount; ++slot) {
        if (!impl->ready[slot].load(std::memory_order_acquire))
            continue;
        impl->synths[slot]->process(outs, frameCount);
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            float* out = output + static_cast<std::size_t>(frame) * channels;
            out[0] += impl->left[frame];
            if (channels > 1)
                out[1] += impl->right[frame];
        }
    }
}
