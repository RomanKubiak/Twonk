// Resonator parameters, shared by the DSP and the panel.
//
// The order is the host's parameter order. Once a build is released,
// only append: hosts may store parameters by index.

#pragma once

#include <atomic>

enum rs_param {
    // Knobs, as pot positions 0..1 (the DSP applies the hardware's laws).
    RS_FREQUENCY,       // quantized to semitones, +-30 around the note
    RS_STRUCTURE,
    RS_BRIGHTNESS,
    RS_DAMPING,
    RS_POSITION,
    // Attenuverters (noon is off).
    RS_BRIGHTNESS_AMT,
    RS_FREQUENCY_AMT,   // FM
    RS_DAMPING_AMT,
    RS_STRUCTURE_AMT,
    RS_POSITION_AMT,
    // The hardware's buttons and hidden settings.
    RS_POLYPHONY,       // 1, 2, 3 (long press) or 4
    RS_MODEL,           // 0..5: three on the button, three bonus models
    RS_STRING_SYNTH,    // the easter egg: a string synth with effects
    // Plugin-only.
    RS_MIDI_STRUM,      // MIDI notes strum
    RS_INPUT_MODE,      // IN jack: 0 auto, 1 always patched, 2 unplugged
    RS_INPUT_GAIN,      // dB
    RS_STEREO,          // 0 = ODD + EVEN on both channels, 1 = left ODD, right EVEN
    RS_VOLUME,          // attenuator, 1 = the module's level; gain = v^2
    // Input jacks, in volts (-5..+5). 0 V exactly is "nothing patched".
    RS_STRUM_CV,
    RS_VOCT_CV,
    RS_FREQUENCY_CV,
    RS_STRUCTURE_CV,
    RS_BRIGHTNESS_CV,
    RS_DAMPING_CV,
    RS_POSITION_CV,
    // Panel settings (hidden, not automatable), from the settings menu.
    RS_MARKS_TUNE,      // marks where Structure sounds in tune
    RS_MARKS_OCTAVE,    // marks where it sounds in tune, octaves away
    // Plugin-only, added in 1.0.2.
    RS_MIDI_PITCH,      // MIDI notes and pitch bend set the pitch (V/Oct)
    RS_PARAM_COUNT
};

static const float RS_CV_MIN = -5.0f;
static const float RS_CV_MAX = 5.0f;
static const float RS_GATE_THRESHOLD = 1.0f;
static const float RS_INPUT_GAIN_MIN = -24.0f;
static const float RS_INPUT_GAIN_MAX = 12.0f;
static const int RS_MODEL_COUNT = 6;

enum { RS_INPUT_AUTO, RS_INPUT_PATCHED, RS_INPUT_UNPLUGGED, RS_INPUT_MODE_COUNT };

static inline bool rs_is_jack(int param)
{
    return param >= RS_STRUM_CV && param <= RS_POSITION_CV;
}

static inline bool rs_is_attenuverter(int param)
{
    return param >= RS_BRIGHTNESS_AMT && param <= RS_POSITION_AMT;
}

static const char* const rs_model_names[RS_MODEL_COUNT] = {
    "Modal resonator",
    "Sympathetic strings",
    "Modulated/inharmonic string",
    "FM voice",
    "Sympathetic strings, quantized",
    "String and reverb",
};
static const char* const rs_model_short[RS_MODEL_COUNT] = {
    "MODAL", "SYMPATHETIC", "STRING", "FM", "SYMP. QUANT.", "STRING+VERB",
};
// The string synth's effects, chosen by the same button (FxType).
static const char* const rs_fx_names[RS_MODEL_COUNT] = {
    "Formant filter", "Chorus", "Reverb", "Formant filter 2", "Ensemble", "Reverb 2",
};
static const char* const rs_input_mode_names[RS_INPUT_MODE_COUNT] = {
    "Auto: patched while the input has signal",
    "Patched: always the audio input",
    "Unplugged: the internal exciter",
};

// What the DSP shares with the panel (DPF direct access). Written by the
// audio thread, read by the panel; plain atomics, no locks.
struct rs_shared {
    std::atomic<unsigned> strums { 0 };      // counts strums, for the LED flash
    std::atomic<bool> input_patched { false };  // the IN jack, as Auto sees it
};

// The shared block of a plugin instance (from getPluginInstancePointer).
rs_shared* rs_shared_of(void* plugin);
