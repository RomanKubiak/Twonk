#pragma once

#include "cell/Abi.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

/// @file cell/Slicer.hpp
/// @brief What the core and the SLICER's cell share, in the memory after cell::Shared.
///
/// The SLICER is a sample slicer after INTERSECT (tucktuckg00se): a sample cut into slices, each on
/// a key, each with the sample's settings until it locks one of its own. The core keeps the kit
/// (the sample and its slices) and edits it; the cell plays it.
///
/// The sample sits in one of two banks. The core writes a new one into the bank the cell is not
/// reading, then the kit that names it; the cell takes the kit at a block's start and says which
/// bank it now reads, so the other is free again. The kit is behind a sequence number (odd while
/// the core writes it), so the cell never takes half of one: it keeps the one it has and looks
/// again at the next block.
namespace cell {

constexpr int maxSlices = 64;   ///< Slices a kit can have.
constexpr int slicerVoices = 16;   ///< Voices the cell plays at once.
constexpr std::uint32_t slicerBankFrames = 64u * 48000u;   ///< a bank: 64 s at 48 kHz

/// @brief A slice's settings, each a float; the sample's are the defaults, a slice's own the ones
///        it has locked.
enum SliceField : int {
    sfPitch,          ///< semitones, -24 .. 24
    sfFine,           ///< cents, -100 .. 100
    sfVolume,         ///< dB, -36 .. 12
    sfPan,            ///< -1 .. 1
    sfAttack,         ///< seconds
    sfDecay,
    sfSustain,        ///< 0 .. 1
    sfRelease,
    sfReverse,        ///< 0 / 1
    sfLoop,           ///< 0 off, 1 loop, 2 ping-pong
    sfOneShot,        ///< 0 / 1: plays to its end, whatever the key does
    sfChoke,          ///< 0 none, 1 .. 8: a slice cuts the others of its group
    sfSync,           ///< 0 / 1: repitched to the transport's tempo (the sample's own from its beats)
    sfFilter,         ///< 0 off, 1 low-pass, 2 high-pass, 3 band-pass
    sfCutoff,         ///< Hz
    sfReso,           ///< 0 .. 1
    sfDrive,          ///< 0 .. 1
    sfEnvAmount,      ///< the filter envelope, semitones -48 .. 48
    sfEnvDecay,       ///< its decay, seconds (attack 0, sustain 0)
    sfKeyTrack,       ///< 0 .. 1: the cutoff follows the key (chromatic)
    sfFieldCount
};

/// @brief How a field is shown and set: its name, range, default and whether it is a choice.
struct SliceFieldSpec {
    const char* id;   ///< The key it is kept under in a kit's file and a session.
    const char* label;   ///< The name on the screen.
    /// Its range, in the units of @ref SliceField, ...
    float min, max, def;   ///< ... and its default.
    int options;   ///< > 0: a choice of that many (named by @ref sliceFieldOption)
    bool log;      ///< a knob over it is logarithmic
};

/// @brief How field @p f is shown and set. @p f is a @ref SliceField and is not checked.
inline const SliceFieldSpec& sliceField(int f)
{
    static const SliceFieldSpec specs[sfFieldCount] = {
        {"pitch", "PITCH", -24.0f, 24.0f, 0.0f, 0, false},
        {"fine", "FINE", -100.0f, 100.0f, 0.0f, 0, false},
        {"volume", "VOLUME", -36.0f, 12.0f, 0.0f, 0, false},
        {"pan", "PAN", -1.0f, 1.0f, 0.0f, 0, false},
        {"attack", "ATTACK", 0.001f, 4.0f, 0.002f, 0, true},
        {"decay", "DECAY", 0.005f, 8.0f, 0.3f, 0, true},
        {"sustain", "SUSTAIN", 0.0f, 1.0f, 1.0f, 0, false},
        {"release", "RELEASE", 0.003f, 8.0f, 0.03f, 0, true},
        {"reverse", "REVERSE", 0.0f, 1.0f, 0.0f, 2, false},
        {"loop", "LOOP", 0.0f, 2.0f, 0.0f, 3, false},
        {"oneshot", "ONE SHOT", 0.0f, 1.0f, 1.0f, 2, false},
        {"choke", "CHOKE", 0.0f, 8.0f, 0.0f, 9, false},
        {"sync", "SYNC", 0.0f, 1.0f, 0.0f, 2, false},
        {"filter", "FILTER", 0.0f, 3.0f, 0.0f, 4, false},
        {"cutoff", "CUTOFF", 30.0f, 18000.0f, 8000.0f, 0, true},
        {"reso", "RESO", 0.0f, 1.0f, 0.1f, 0, false},
        {"drive", "DRIVE", 0.0f, 1.0f, 0.0f, 0, false},
        {"envamt", "ENV AMT", -48.0f, 48.0f, 0.0f, 0, false},
        {"envdecay", "ENV DECAY", 0.005f, 4.0f, 0.3f, 0, true},
        {"keytrack", "KEY TRK", 0.0f, 1.0f, 0.0f, 0, false},
    };
    return specs[f];
}

/// @brief The name of choice @p v of field @p f; "" when the field has no such choice.
inline const char* sliceFieldOption(int f, int v)
{
    static const char* offOn[] = {"OFF", "ON"};
    static const char* loops[] = {"OFF", "LOOP", "PING-PONG"};
    static const char* chokes[] = {"NONE", "1", "2", "3", "4", "5", "6", "7", "8"};
    static const char* filters[] = {"OFF", "LOW", "HIGH", "BAND"};
    const SliceFieldSpec& s = sliceField(f);
    if (v < 0 || v >= s.options) return "";
    if (f == sfLoop) return loops[v];
    if (f == sfChoke) return chokes[v];
    if (f == sfFilter) return filters[v];
    return offOn[v];
}

/// @brief One slice: its frames in the sample, its key, the fields it has locked.
struct KitSlice {
    /// Its first frame in the sample ...
    std::uint32_t start, end;   ///< ... and the one past its last.
    std::uint32_t lock;         ///< bit f: field f is the slice's own
    float value[sfFieldCount];   ///< By @ref SliceField; one counts only where @c lock has its bit.
};

/// @brief How the keys play the kit.
enum KeyMode : std::uint32_t {
    keysSlices,      ///< a key a slice, from the base note up
    keysChromatic,   ///< the selected slice across the keys, at its pitch on the base note
};

/// @brief The kit as the cell plays it: the sample's place and settings, and its slices.
struct Kit {
    std::uint32_t bank;          ///< the bank the sample is in, 0 or 1
    std::uint32_t frames;        ///< its length; 0: no sample
    std::uint32_t rate;          ///< the rate it was taken at
    float beats;                 ///< how many beats it lasts (for SYNC); 0: unknown
    std::uint32_t sliceCount;   ///< How many of @c slice are filled.
    std::int32_t baseNote;       ///< slice 0's key, or the chromatic slice's root
    std::uint32_t keyMode;   ///< @ref KeyMode
    std::int32_t chromaticSlice; ///< the slice the keys play in keysChromatic
    float gain;                  ///< the kit's level, linear
    float velocity;              ///< 0 .. 1: how much the key's velocity sets the level
    float value[sfFieldCount];   ///< the sample's settings: every slice's, unless locked
    KitSlice slice[maxSlices];   ///< The slices, by index.
};

/// @brief The memory after cell::Shared.
struct SlicerPort {
    // the core's
    alignas(cacheLine) std::atomic<std::uint32_t> kitSeq;   ///< odd while the kit is written
    Kit kit;   ///< The kit; read it only between two equal, even values of @c kitSeq.
    // the cell's
    alignas(cacheLine) std::atomic<std::uint32_t> reading;  ///< the bank its voices read + 1 (0: none)
    std::atomic<std::uint32_t> kitTaken;                    ///< the kitSeq it last took
    std::atomic<float> voiceAt[slicerVoices];               ///< where each voice is, 0 .. 1 of the sample; < 0 silent
    std::atomic<std::int32_t> voiceSlice[slicerVoices];     ///< the slice each plays (-1: the whole sample)
    std::atomic<float> auditionAt;                          ///< the whole sample's playhead (AUDITION), < 0 stopped
    // the banks: left then right, slicerBankFrames each
    alignas(cacheLine) float bank[2][2][slicerBankFrames];   ///< By bank, channel and frame.
};

/// @brief The bytes the SLICER's cell needs after cell::Shared (Shared::extraBytes).
constexpr std::size_t slicerPortBytes() { return sizeof(SlicerPort); }

/// @brief The SLICER's controls in the panel block (besides the common ones of cell/Instrument.hpp).
enum SlicerControl : int {
    slAudition,       ///< count: each press plays the whole sample from its start
    slAuditionStop,   ///< count: stops it
    slControlCount
};

/// @brief A field of slice @p s as it plays: its own, or the sample's.
inline float sliceValue(const Kit& k, int s, int f)
{
    const KitSlice& sl = k.slice[s];
    return (sl.lock >> f) & 1u ? sl.value[f] : k.value[f];
}

}  // namespace cell
