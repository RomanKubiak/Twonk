#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

/// @file Chip.hpp
/// @brief Classic sound chips, emulated, each played as a small polyphonic instrument.

namespace chip {

/// @brief The chips a CHIP slot can hold. New ones go at the end: a session stores the number.
enum class Type : int {
    none,
    opl3,      ///< Yamaha YMF262 (Sound Blaster), 2-operator FM
    opll,      ///< Yamaha YM2413 (PortaSound PSS, MSX-MUSIC), 15 built-in instruments and one of its own
    opm,       ///< Yamaha YM2151 (DX21/DX100 era, X68000), 4-operator FM
    opn2,      ///< Yamaha YM2612 (Mega Drive), 4-operator FM
    opz,       ///< Yamaha YM2414 (TX81Z, DX11), 4-operator FM with 8 waveforms
    opq,       ///< Yamaha YM3806 (PSR-60/70), 4-operator FM with 2 waveforms
    sid6581,   ///< MOS 6581 SID (C64, the early filter)
    sid8580,   ///< MOS 8580 SID (C64C, the later filter)
    ay,        ///< General Instrument AY-3-8910 (Schneider / Amstrad CPC, Spectrum 128, Atari ST)
    sn76489,   ///< TI SN76489 (Master System, BBC Micro)
    nes,       ///< Ricoh 2A03 (NES): two pulses, a triangle, noise
    gameboy,   ///< Game Boy DMG: two pulses, a wavetable channel, noise
    pokey,     ///< Atari POKEY (Atari 400/800, arcade)
    scc,       ///< Konami SCC (MSX cartridges): five wavetable channels
    cz,        ///< NEC/Casio uPD933 (CZ-101, CZ-1000): Phase Distortion
    mt65,      ///< NEC/Casio uPD931 (MT-65, CT-8000): 16-step waves, 8 voices
    esq1,      ///< Ensoniq ESQ-1: the whole machine, running its own OS ROM (one at a time)
    sp0256,    ///< GI SP0256-AL2 Narrator: allophone speech
    votrax,    ///< Votrax SC-01A: phoneme speech
    tms5220,   ///< TI TMS5220: LPC speech (the phrases of Zaccaria's Zankor)
    count
};

const char* typeName(Type type);       ///< @brief "OPL3", "SID 6581", ...
const char* typeTitle(Type type);      ///< @brief What it is, for the screen: "Yamaha YMF262 - Sound Blaster FM"

/// @brief One knob of a chip's patch. Every value is a whole number, as the chips' registers are.
struct ParamSpec {
    const char* key;      ///< short id: "op1.ar"
    const char* label;    ///< as on the screen: "AR"
    const char* group;    ///< the box it sits in: "OP 1", "FILTER" ...
    /// The range and the default, both ends included.
    int min, max, def;
    const char* const* names = nullptr;   ///< a name for each value, for a switch; else a number
};

/// @brief The patch knobs of @p type (empty for none). At most @ref maxParams.
const std::vector<ParamSpec>& params(Type type);
constexpr int maxParams = 192;   ///< a slot of the rack keeps this many values

/// @brief A preset patch: a name, and the knobs it sets (by key); the rest stay at their defaults.
struct Preset {
    /// As the preset list shows it.
    const char* name;
    /// A ParamSpec::key and its value.
    std::vector<std::pair<const char*, int>> values;
};
/// @brief The presets of @p type (empty for none).
const std::vector<Preset>& presets(Type type);
/// @brief Every knob of @p type as preset @p index sets it (the defaults, then the preset's).
std::vector<int> presetValues(Type type, int index);

/// @brief One emulated chip, played as an instrument: notes go to its channels, the patch
///        knobs to its registers. Everything runs on the audio thread.
class Chip {
public:
    virtual ~Chip() = default;
    /// @brief How many notes it plays at once (its channels, for most).
    virtual int voices() const = 0;
    /// @brief The output's sample rate; the chip runs at its own and is resampled.
    virtual void setRate(double rate) = 0;
    /// @brief Knob @p index of the patch to @p value; the chip's channels follow at once.
    virtual void setParam(int index, int value) = 0;
    /// @brief Start MIDI note @p note on channel @p voice (0 .. voices() - 1), @p velocity 1..127.
    virtual void noteOn(int voice, int note, int velocity) = 0;
    /// @brief Let go of the note on @p voice: it releases (a speech chip finishes its word).
    virtual void noteOff(int voice) = 0;
    /// @brief Render @p frames into @p left and @p right (overwritten).
    virtual void render(float* left, float* right, unsigned int frames) = 0;
    /// @brief Whether every voice has died away, though the output may still move a little (an
    ///        idle chip's offset through a filter that an LFO sweeps): the rack may stop rendering.
    virtual bool resting() const { return false; }

    // --- a whole machine with a front panel of its own (the ESQ-1) ------------------------
    /// @brief What its display shows: two rows of 40, and which characters are underlined.
    struct PanelText {
        char text[2][41] = {};   ///< each row ends with a 0
        bool underline[2][40] = {};   ///< by row and character
    };
    /// @brief Its display, for the screen. Any thread. @return false when it has none.
    virtual bool panelText(PanelText&) const { return false; }
    /// @brief A button of its panel pressed or let go (the machine's own key code). Any thread.
    virtual void panelButton(int, bool) {}
    /// @brief An analog control of its panel moved: 0 the data entry slider, 1 the pitch
    ///        wheel, 2 the mod wheel; @p value 0..1. Any thread.
    virtual void panelAnalog(int, float) {}
    /// @brief Raw MIDI for the machine's MIDI in (SysEx dumps), sent at MIDI's pace. Any thread.
    virtual void sendMidi(const std::vector<unsigned char>&) {}
    /// @brief A machine's stored programs (the ESQ-1's 40 internal ones, 102 bytes each, in its
    ///        SysEx layout), as last seen. Any thread. @return false when it has none.
    virtual bool programs(std::vector<unsigned char>&) const { return false; }
    /// @brief Overwrite stored programs from @p first on with @p data (whole programs), then
    ///        select program @p select (-1: none). Any thread; applied at the next block.
    virtual void writePrograms(int, const std::vector<unsigned char>&, int) {}
};

/// @brief Where machines look for their ROMs (a folder per machine: roms/esq1/...) and keep
///        their battery-backed memory. Set once at start-up.
void setFolders(const std::string& roms, const std::string& data);
const std::string& romFolder();   ///< as set; "roms" before
const std::string& dataFolder();   ///< as set; "." before

// --- the CZ's patch layout, for its editor -----------------------------------------------------
int czLineBase(int line);            ///< @brief First knob of line @p line (0, 1): wave 1, wave 2, DCW KF, DCA KF.
int czEnvBase(int line, int env);    ///< @brief First knob of an envelope (0 DCO, 1 DCW, 2 DCA): 8 rates, 8 levels, sustain, end.
const char* const* czWaveformNames();   ///< @brief The CZ's eight waveforms' names.

// --- the SID's patch layout, for its editor ----------------------------------------------------
/// @brief Knobs a SID voice has: TRI SAW PULSE NOISE SYNC RING TEST, PW, COARSE, FINE, GLIDE,
///        A D S R, WAVETABLE (on, rate, length, loop, 8 steps of wave bits / PW / arp), then
///        the pitch LFO and the PW LFO (shape, rate, depth, delay each).
constexpr int sidVoiceSize = 51;
int sidVoiceBase(int voice);         ///< @brief First knob of voice @p voice (0..2).
int sidGlobalBase();                 ///< @brief First of the shared ones: filter V1 V2 V3 EXT, LP BP HP, CUTOFF, RES, its LFO, V3 OFF, VOLUME, VOICES.
const char* const* sidLfoNames();   ///< @brief The LFOs' five shapes, by their knob's value.

/// @brief A new chip of @p type, with its patch at the defaults, or null for none.
std::unique_ptr<Chip> make(Type type);

}  // namespace chip
