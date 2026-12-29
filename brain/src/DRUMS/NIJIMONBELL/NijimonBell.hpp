#pragma once

#include "cell/Drum.hpp"
#include "dsp/CowbellEngine.h"

/// @file NijimonBell.hpp
/// @brief Nijimon Bell's 808 cowbell (hergezod/Nijimon-Bell, MIT, see upstream/LICENSE) as a
///        DRUMSYNTH model: two detuned squares, one bandpass, drive, gain.
///
/// upstream/dsp is the plugin's engine as it is; this only feeds it. Its five knobs are the
/// controls, in its order; TUNE is ours (the plugin is played by the note: C4 is 540/800 Hz), in
/// semitones, added to the hit's pitch. A hit's cutoff moves TONE, its decay DECAY and its reso
/// BITE, by up to half their range, for that hit alone (GROOVE's movement over a pattern).
class NijimonBell {
public:
    enum Control : int {
        bite = 0,   ///< 0 .. 1
        decay,      ///< 0 .. 1
        tone,       ///< 0 .. 1
        drive,      ///< 0 .. 1
        gain,       ///< 0 .. 1
        tune,       ///< -24 .. 24 semitones
        controlCount,
    };

    void prepare(unsigned int sampleRate);
    /// @brief Control @p index as the core keeps it (DrumSynth, nb.*).
    void set(int index, float value);
    void block(double /*tempo*/, bool /*hits*/) {}
    static constexpr bool gateWithHit = true;   ///< a cowbell is struck, not held

    void hit(const cell::DrumHit& h);
    void release() {}
    void silence();
    /// @brief Fills @p left and @p right; false once the last hit has played out.
    bool render(float* left, float* right, unsigned int frames);

private:
    nb::ParameterValues values() const;

    nb::CowbellEngine engine;
    float controls[controlCount] = {0.32f, 0.24f, 0.34f, 0.38f, 0.76f, 0.0f};
    unsigned int rate = 48000;
    unsigned int ringing = 0;   ///< frames the last hit can still be heard for
};
