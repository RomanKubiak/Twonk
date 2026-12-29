#include "runtime/Drum.hpp"
#include "DRUMS/DrumModels.hpp"

#include <optional>

/// @file rackattack/main.cpp
/// @brief The ATTACK cell: one voice of the Waldorf RackAttack model (src/DRUMS/RACKATTACK/RackDrum.cpp), as the
///        DRUMSYNTH tracks play it.
///
/// Its controls are the ATTACK parameters of a drum voice, DrumSynth::raO1Shape to raTranspose, in
/// their own 0..127 values; the settings come from them through DrumModels.hpp, the very mapping
/// the core used when it played this model itself.

namespace {

class RackAttack {
public:
    static constexpr int first = DrumSynth::raO1Shape;
    static constexpr int controlCount = DrumSynth::raTranspose - first + 1;   ///< 72
    static constexpr bool gateWithHit = true;

    void prepare(unsigned int sampleRate)
    {
        rate = sampleRate;
        drum.emplace();
        drum->setSampleRate(rate);
    }
    void set(int c, float value) { values[c] = value; }
    /// @brief As the core did: a block is made when the voice sounds or a hit falls in it - and then
    ///        all of it, the stretch before the hit too, so what runs on its own (the LFOs) keeps its pace.
    void block(double tempo, bool hits)
    {
        busy = drum->sounding() || hits;
        if (!busy) return;
        settings = rackSettingsFrom([this](int which) { return values[which - first]; });
        drum->setTempo(static_cast<float>(tempo));
        drum->update(settings);
    }
    void hit(const cell::DrumHit& h) { drum->hit(settings, RackDrum::Hit{h.level, h.pitch, h.cutoff, h.reso, h.decay, h.gate}); }
    void release() {}   // the gate came with the hit
    void silence() { prepare(rate); }
    bool render(float* left, float* right, unsigned int frames)
    {
        if (!busy) return false;
        std::fill_n(left, frames, 0.0f);   // RackDrum adds
        std::fill_n(right, frames, 0.0f);
        drum->process(left, right, frames);
        return true;
    }

private:
    std::optional<RackDrum> drum{std::in_place};
    RackDrum::Settings settings{};
    float values[controlCount] = {};
    unsigned int rate = 48000;
    bool busy = false;
};

}  // namespace

TWONK_DRUM_CELL(RackAttack, "rackattack")
