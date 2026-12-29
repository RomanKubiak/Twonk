#pragma once

/// @file ToneBender.hpp
/// @brief The DRIVE insert's TBEND model: a Sola Sound Tone Bender MkII - three germanium
///        transistors, ATTACK and LEVEL - with a noise gate and low and high cuts around it.

/// @brief One channel of the Tone Bender.
///
/// The MkII's circuit: a small input capacitor into Q1 (the bass thins before anything clips),
/// a mild first stage, then Q2 and Q3 direct-coupled with the ATTACK pot setting how hard they
/// are driven - germanium, so the clipping is soft and lopsided (the bias sits off centre and
/// the two halves of the wave flatten differently), and starved of bias it sputters, the quiet
/// tail breaking up into a gated splutter. Around it, as the DRIVE insert has them:
///
/// - LO CUT: a high-pass ahead of the fuzz, 20 Hz (0, out of the way) to 800 Hz.
/// - HI CUT: a two-pole low-pass after it, 20 kHz (0, out of the way) down to 1 kHz.
/// - GATE: a downward expander on the output, keyed by the input, its threshold from off (0)
///   up to -20 dBFS - the fuzz's gain raises the hiss between notes, the gate takes it out.
/// - TONE (the insert's) is the transistors' BIAS: 0.5 is the pedal as built, lower starves it
///   (sputter, gating), higher cleans it up toward a smoother, more symmetrical fuzz.
class ToneBender {
public:
    /// @brief Clear everything and set the time constants for @p sampleRate (Hz; 0 or less is taken as 48000).
    void init(float sampleRate);
    /// @brief Every value 0..1: @p attack the fuzz, @p bias the insert's TONE, @p level the
    ///        output; @p gate, @p loCut, @p hiCut 0 for out of the way.
    void set(float attack, float bias, float level, float gate, float loCut, float hiCut);
    /// @brief One sample through the pedal, all of it. Audio thread.
    float process(float in);
    /// @brief LO CUT alone, keying the gate - ahead of another model's shaper.
    float pre(float in);
    /// @brief HI CUT and GATE alone - after another model's shaper.
    float post(float v);

    static float loCutHz(float v);   ///< LO CUT's corner for @p v 0..1: 20 to 800 Hz
    static float hiCutHz(float v);   ///< HI CUT's corner for @p v 0..1: 20 kHz down to 1 kHz
    static float gateDb(float v);   ///< the gate's threshold (v > 0)

private:
    float fs = 48000.0f;
    // settings, worked out in set()
    float gain2 = 1.0f, bias = 0.0f, deadZone = 0.0f, out = 1.0f;
    float loA = 0.0f, inA = 0.0f, midA = 0.0f, lpA = 0.0f;
    float hcG = 0.0f;
    float thresh = 0.0f;
    bool gateOn = false, hiCutOn = false;
    float gateAtt = 0.0f, gateRel = 0.0f, gainAtt = 0.0f, gainRel = 0.0f;
    // state
    float lo = 0.0f, input = 0.0f, mid = 0.0f, lp = 0.0f;
    float hc1 = 0.0f, hc2 = 0.0f;
    float env = 0.0f, gateGain = 1.0f;
    float dcIn = 0.0f, dcOut = 0.0f;
};
