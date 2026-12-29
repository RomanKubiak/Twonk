#include "DrumSynth.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "Sequencer.hpp"
#include "CELLS/SynthCell.hpp"
#include "cell/Drum.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <string>

/// @file DrumSynth.cpp
/// @brief Drum voices, each made by its model's cell: ATTACK (src/DRUMS/RACKATTACK, RackDrum.cpp),
///        BLAST (src/DRUMS/BLAST, BlastDrum.cpp), GEONKICK (src/DRUMS/GEONKICK) or WEIRDDRUMS
///        (src/DRUMS/WEIRDDRUMS). What a parameter means is in DrumParams.cpp, what ATTACK and BLAST
///        make of them in DrumModels.hpp.

namespace {

/// @brief One voice: its model, whether its track is in use, a cell for each model, and the hits
///        waiting for the next block.
struct Voice {
    static constexpr std::size_t maxHitsPerBlock = 32;

    /// @brief A hit waiting for its frame in the current block.
    struct Queued {
        DrumSynth::Hit hit;
        unsigned int frame = 0;
    };

    std::atomic<int> model{DrumSynth::modelAttack};
    std::atomic<bool> active{false};
    std::array<std::unique_ptr<InstrumentCell>, DrumSynth::modelCount> cells;
    std::array<Queued, maxHitsPerBlock> queued;
    std::size_t queuedCount = 0;
    /// @brief A parameter lock that holds, or begins in the next block.
    struct Lock {
        int param = 0;
        float value = 0.0f;
        std::uint64_t left = 0;   ///< Frames from the next block's start to its end.
        bool fresh = true;
    };
    std::array<Lock, 64> locks{};
    std::size_t lockCount = 0;

    /// @brief Each model's cell on while it is the one this voice plays and the track is in use.
    void refresh()
    {
        const int m = model.load(std::memory_order_relaxed);
        const bool on = active.load(std::memory_order_relaxed);
        for (int c = 0; c < DrumSynth::modelCount; ++c)
            cells[static_cast<std::size_t>(c)]->control(cell::ctlOn, on && c == m ? 1.0f : 0.0f);
    }
};

const char* const modelNames[DrumSynth::modelCount] = {"attack", "blast", "geonkick", "weird", "bell", "mesh", "acoustic"};

}  // namespace

/// @brief The voices and their render scratch.
struct DrumSynth::Impl {
    static constexpr std::size_t scratchFrames = 8192;
    std::array<Voice, voiceCount> voices;
    std::vector<float> left = std::vector<float>(scratchFrames);
    std::vector<float> right = std::vector<float>(scratchFrames);
    std::vector<float> sumLeft = std::vector<float>(scratchFrames);
    std::vector<float> sumRight = std::vector<float>(scratchFrames);
    ChannelMixer* mixer = nullptr;  ///< Where the voices go (not owned), or nullptr.
};

DrumSynth::DrumSynth() : impl(std::make_unique<Impl>())
{
    for (int v = 0; v < voiceCount; ++v) {
        Voice& voice = impl->voices[static_cast<std::size_t>(v)];
        for (int m = 0; m < modelCount; ++m)
            voice.cells[static_cast<std::size_t>(m)] = std::make_unique<InstrumentCell>(
                cellProgram(m), "DRUM " + std::to_string(v + 1) + " " + modelNames[m], controlCount(m));
        for (int p = 0; p < paramCount; ++p) setParam(v, p, info(p).def);
    }
}

DrumSynth::~DrumSynth() = default;

void DrumSynth::setParam(int voice, int param, float value)
{
    if (voice < 0 || voice >= voiceCount || param < 0 || param >= paramCount)
        return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    if (param == model) {
        v.model.store(std::clamp(static_cast<int>(std::lround(value)), 0, modelCount - 1), std::memory_order_relaxed);
        v.refresh();
        return;
    }
    const int m = modelOf(param);
    if (m < 0) return;
    v.cells[static_cast<std::size_t>(m)]->control(param - firstParam(m), cellValue(param, value));
}

void DrumSynth::setVoiceActive(int voice, bool active)
{
    if (voice < 0 || voice >= voiceCount) return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    v.active.store(active, std::memory_order_relaxed);
    v.refresh();
}

std::vector<InstrumentCell*> DrumSynth::cells()
{
    std::vector<InstrumentCell*> all;
    for (Voice& v : impl->voices)
        for (auto& c : v.cells) all.push_back(c.get());
    return all;
}

void DrumSynth::hit(int voice, const Hit& hit, unsigned int frame)
{
    if (voice < 0 || voice >= voiceCount)
        return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    if (v.queuedCount < v.queued.size())
        v.queued[v.queuedCount++] = Voice::Queued{hit, frame};
}

void DrumSynth::lock(int voice, int param, float value, unsigned int frame, std::uint32_t frames)
{
    if (voice < 0 || voice >= voiceCount || param < 0 || param >= paramCount || param == model || frames == 0) return;
    Voice& v = impl->voices[static_cast<std::size_t>(voice)];
    if (v.lockCount == v.locks.size()) {   // the oldest makes room
        std::copy(v.locks.begin() + 1, v.locks.end(), v.locks.begin());
        --v.lockCount;
    }
    v.locks[v.lockCount++] = {param, value, static_cast<std::uint64_t>(frame) + frames, true};
}

void DrumSynth::setMixer(ChannelMixer* mixer)
{
    impl->mixer = mixer;
}

void DrumSynth::begin(unsigned int frameCount, const cell::Transport& transport)
{
    for (Voice& v : impl->voices) {
        // the hits go to the model chosen now; a sound of another one rings on in its cell
        InstrumentCell& now = *v.cells[static_cast<std::size_t>(v.model.load(std::memory_order_relaxed))];
        for (std::size_t h = 0; h < v.queuedCount; ++h) {
            const Hit& from = v.queued[h].hit;
            cell::DrumHit hit;
            hit.level = from.level;
            hit.pitch = from.pitch;
            hit.cutoff = from.cutoff;
            hit.reso = from.reso;
            hit.decay = from.decay;
            hit.gate = from.gate;
            cell::MidiEvent events[cell::maxDrumHitEvents];
            const int n = cell::encodeDrumHit(hit, std::min(v.queued[h].frame, frameCount > 0 ? frameCount - 1 : 0u), events);
            for (int e = 0; e < n; ++e) now.sendAt(events[e]);
        }
        v.queuedCount = 0;
        std::size_t kept = 0;
        const int m = v.model.load(std::memory_order_relaxed);
        for (std::size_t l = 0; l < v.lockCount; ++l) {   // the newest last: it is the one heard
            Voice::Lock k = v.locks[l];
            if ((k.fresh || k.left >= frameCount) && modelOf(k.param) == m) now.hold(k.param - firstParam(m), cellValue(k.param, k.value));
            if (k.left <= frameCount) continue;
            k.left -= frameCount;
            k.fresh = false;
            v.locks[kept++] = k;
        }
        v.lockCount = kept;
        for (auto& c : v.cells) c->begin(frameCount, transport);
    }
}

void DrumSynth::end(float* output, unsigned int frameCount, unsigned int channels, std::int64_t deadlineNs)
{
    frameCount = std::min<unsigned int>(frameCount, static_cast<unsigned int>(Impl::scratchFrames));
    float* left = impl->left.data();
    float* right = impl->right.data();
    float* sumLeft = impl->sumLeft.data();
    float* sumRight = impl->sumRight.data();
    for (std::size_t index = 0; index < impl->voices.size(); ++index) {
        Voice& v = impl->voices[index];
        bool heard = false;
        for (auto& c : v.cells) {
            if (!c->end(left, right, frameCount, deadlineNs)) continue;
            if (!heard) {
                std::copy_n(left, frameCount, sumLeft);
                std::copy_n(right, frameCount, sumRight);
            } else {
                for (unsigned int f = 0; f < frameCount; ++f) {
                    sumLeft[f] += left[f];
                    sumRight[f] += right[f];
                }
            }
            heard = true;
        }
        if (!heard) continue;
        const int track = Sequencer::trackOf(Sequencer::Kind::drumSynth, static_cast<int>(index));
        if (impl->mixer) {
            impl->mixer->addTrack(track, sumLeft, sumRight, frameCount, output, channels);
            continue;
        }
        for (unsigned int frame = 0; frame < frameCount; ++frame) {
            float* out = output + static_cast<std::size_t>(frame) * channels;
            out[0] += sumLeft[frame];
            if (channels > 1)
                out[1] += sumRight[frame];
        }
    }
}
