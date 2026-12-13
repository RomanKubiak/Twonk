/// @file
/// @brief One ARP-Odyssey-style voice: monophonic, or duophonic like the original.
#pragma once

#include <array>
#include <cstdint>

#include "Drive.hpp"
#include "Env.hpp"
#include "Filter.hpp"
#include "Lfo.hpp"
#include "Osc.hpp"
#include "Patch.hpp"

namespace odyssey {

/// @brief A complete voice: two VCOs, a sub, ring mod and noise into a mixer and
/// resonant filter, two envelopes, an LFO/S&H mod matrix, and per-voice drive.
///
/// The engine holds @ref voiceCount of these, each bound to a MIDI channel
/// (multitimbral). The host edits @ref patch over USB; audio is produced a
/// block at a time by @ref renderBlock, which updates modulation, pitch and
/// the filter coefficients every @ref controlBlock samples and runs only the
/// oscillators, filter and VCA for every sample.
///
/// @note Both the control calls (note and patch edits) and @ref renderBlock run
/// on core 1: Engine queues everything core 0 posts and applies it between
/// blocks, so a voice is never rendered while it is being half-updated.
class Voice {
public:
    /// @brief Prepare the voice and give it a default patch on @p chan.
    /// @param fs sample rate in Hz.
    /// @param chan MIDI channel this voice listens to.
    void init(float fs, std::uint8_t chan);

    /// @brief Press a key (gates the envelopes).
    ///
    /// Keys are remembered as a set, so the pitch rule can look at all of them:
    /// see `PatchDuo`. Pressing a key already held just re-gates.
    /// @param note MIDI note number.
    /// @param vel MIDI velocity, 1..127.
    void noteOn(std::uint8_t note, std::uint8_t vel);

    /// @brief Release a key. The voice keeps playing while any key is held.
    /// @param note MIDI note number.
    void noteOff(std::uint8_t note);

    /// @brief How many keys are held (0..@ref heldMax).
    int heldKeys() const { return heldCount; }

    /// @brief Re-gate the envelopes (MIDI-clock retrigger).
    void retrigger();

    /// @brief Set the mod-wheel value (MIDI CC1).
    /// @param w 0..1.
    void setWheel(float w) { wheel = w; }

    /// @brief Set the pitch-bend offset.
    /// @param semitones bend in semitones.
    void setBend(float semitones) { bend = semitones; }

    /// @brief Whether the voice is currently sounding.
    bool active() const { return isActive; }

    /// @brief The MIDI channel this voice listens to.
    std::uint8_t midiChan() const { return patchData.midiChan; }

    /// @brief Mutable access to the patch (the host edits this).
    Patch& patch() { return patchData; }
    /// @brief Read-only access to the patch.
    const Patch& patch() const { return patchData; }

    /// @brief Render @p frames samples, adding nothing: @p out is overwritten.
    /// @param[out] out the post-drive mono output (still to be routed by the mixer).
    /// @param frames how many samples to write.
    /// @param clockPhase the MIDI clock's position, in 24-ppqn pulses (0 .. divisionCycle).
    /// @param shMidiEdge a MIDI-clock sample&hold edge falls in this block.
    void renderBlock(float* out, int frames, float clockPhase, bool shMidiEdge);
    /// @brief The LFO's and the sample & hold's outputs at the last control block (-1..1).
    float lfoOut() const { return lastLfo; }
    float shOut() const { return lastSh; }

private:
    Patch patchData{};
    float fs = 48000.0f;

    Osc o1, o2, osub;
    Env egAdsr, egAr;
    Lfo lfo;
    Filter filt;
    Drive drv;

    /// @brief How many held keys are remembered.
    ///
    /// Two would cover the duophonic rule, but holding a third key and
    /// releasing one of the first two should fall back to what is still down,
    /// so the whole set is kept.
    static constexpr int heldMax = 8;

    bool isActive = false;
    std::array<std::uint8_t, heldMax> held{};   ///< held keys, in press order
    int heldCount = 0;
    std::uint8_t note = 60;     ///< the key the filter tracks (the lowest, in duo)
    std::uint8_t vel = 0;
    float baseHz1 = 0.0f;       ///< VCO1's key frequency
    float baseHz2 = 0.0f;       ///< VCO2's key frequency
    float wheel = 0.0f;         ///< mod-wheel 0..1
    float bend = 0.0f;          ///< pitch-bend in semitones

    /// @brief Everything @ref renderBlock works out once per control block.
    struct Controls {
        float inc1 = 0.0f, inc2 = 0.0f, incSub = 0.0f;  ///< phase increments, turns/sample
        float pw1 = 0.5f, pw2 = 0.5f;
        float vcaDepth = 0.0f;      ///< mod-matrix contribution to the VCA
        bool lfoPitchMode = false;  ///< VCO2 running in LFO range
    };
    /// @brief Work out the two key frequencies from the held set and the mode.
    void assignPitches();

    /// @brief Recompute @ref Controls and the filter coefficients.
    /// @param ampEnv the envelope driving the VCA; the other one is advanced here,
    ///        since it is only read as a modulation source.
    /// @param clockPhase MIDI clock pulses since the song started, for a synced LFO.
    /// @param shMidiEdge a MIDI clock edge fell in this block (the S&H's MIDI clock).
    /// @param samples the samples this control block covers.
    Controls updateControls(float clockPhase, bool shMidiEdge, int samples, Env& ampEnv);

    unsigned noiseSeed = 0x2545f491u;
    unsigned shNoiseSeed = 0x9e3779b9u;   ///< the sample & hold's own draw on the noise generator
    float shPink[3] = {0.0f, 0.0f, 0.0f};
    bool kbdEdge = false;                 ///< a key went down: the S&H's KBD clock
    float lastLfo = 0.0f, lastSh = 0.0f;
    float pinkState[3] = {0.0f, 0.0f, 0.0f};
};

}  // namespace odyssey
