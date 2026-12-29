#include "runtime/Drum.hpp"
#include "DRUMS/DrumModels.hpp"

#include <optional>

/// @file blast/main.cpp
/// @brief The BLAST cell: one voice of the Blast Beats model (src/DRUMS/BLAST/BlastDrum.cpp), an OPL3 rhythm
///        instrument on a chip of its own, as the DRUMSYNTH tracks play it.
///
/// Its controls are the BLAST parameters of a drum voice, DrumSynth::bbInstrument to bbWiggle; the
/// settings come from them through DrumModels.hpp, the mapping the core used when it played this
/// model itself.

namespace {

class Blast {
public:
    static constexpr int first = DrumSynth::bbInstrument;
    static constexpr int controlCount = DrumSynth::bbWiggle - first + 1;   ///< 26
    static constexpr bool gateWithHit = true;

    void prepare(unsigned int sampleRate)
    {
        rate = sampleRate;
        drum.emplace();
        drum->setSampleRate(rate);
    }
    void set(int c, float value) { values[c] = value; }
    /// @brief As the core did: a block is made when the voice sounds or a hit falls in it, all of it.
    void block(double, bool hits)
    {
        busy = drum->sounding() || hits;
        if (!busy) return;
        settings = blastSettingsFrom([this](int which) { return values[which - first]; });
        drum->update(settings);
    }
    void hit(const cell::DrumHit& h) { drum->hit(settings, BlastDrum::Hit{h.level, h.pitch, h.cutoff, h.decay, h.gate}); }
    void release() {}   // the gate came with the hit
    void silence() { prepare(rate); }
    bool render(float* left, float* right, unsigned int frames)
    {
        if (!busy) return false;
        drum->process(left, frames);   // mono, written over
        std::copy_n(left, frames, right);
        return true;
    }

private:
    std::optional<BlastDrum> drum{std::in_place};
    BlastDrum::Settings settings{};
    float values[controlCount] = {};
    unsigned int rate = 48000;
    bool busy = false;
};

}  // namespace

TWONK_DRUM_CELL(Blast, "blast")
