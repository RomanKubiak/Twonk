#pragma once

#include "Looper.hpp"
#include "CELLS/SynthCell.hpp"
#include "cell/Slicer.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @file Slicer.hpp
/// @brief The LOOP page's SLICER: a sample (a grabbed loop, a WAV) cut into slices played from the
///        keys, after INTERSECT. The core keeps and edits the kit; the cell plays it
///        (cell/Slicer.hpp, src/LOOP/SLICER).

/// @brief The SLICER's cell, from the core: an instrument with the kit in its shared memory.
class SlicerCell final : public InstrumentCell {
public:
    SlicerCell() : InstrumentCell("slicer", "LOOP slicer", cell::slControlCount, cell::slicerPortBytes()) {}
    /// @brief Play the whole sample from its start.
    void audition() { control(cell::slAudition, control(cell::slAudition) + 1.0f); }
    /// @brief ... and stop it.
    void stopAudition() { control(cell::slAuditionStop, control(cell::slAuditionStop) + 1.0f); }
};

/// @brief The kit and its edits. The control thread's, all of it; @ref poll hands it to the cell.
///
/// The slices lie end to end over the whole sample: cuts split it, and a slice's settings are the
/// sample's but for the ones it has locked (INTERSECT's inheritance). A slice cut in two gives both
/// halves its locks; two slices joined keep the first's.
class Slicer {
public:
    using Slice = cell::KitSlice;   ///< One slice: its frames and the settings it has locked.
    explicit Slicer(SlicerCell& cell) : cell(cell) { defaults(); }   ///< @param cell not owned; it outlives this.

    // --- the sample ------------------------------------------------------------------------------
    /// @brief Take @p loop (a copy) as the sample, recorded at @p rate: one slice over it all,
    ///        the settings kept. Longer than a bank holds, it is cut short.
    void load(const Looper::Loop& loop, unsigned int rate);
    /// @brief The sample from a WAV file, its beats from @p bpm. @return false, with @p error.
    bool loadWav(const std::string& path, unsigned int rate, double bpm, std::string& error);
    bool empty() const { return !sample || sample->frames() == 0; }   ///< @brief Whether there is no sample.
    const Looper::Loop* source() const { return sample.get(); }   ///< @brief The sample (null: none).
    std::size_t frames() const { return sample ? sample->frames() : 0; }   ///< @brief The sample's length in frames, 0 without one.
    unsigned int rate() const { return sampleRate; }   ///< @brief The rate it was taken at, in Hz.
    double beats() const { return sample ? sample->beats : 0.0; }   ///< @brief How many beats it lasts, 0 when that is not known.
    void setBeats(double b);   ///< @brief How many beats the sample lasts (SYNC).

    // --- the slices ------------------------------------------------------------------------------
    int count() const { return static_cast<int>(slices.size()); }   ///< @brief How many slices there are.
    const Slice& slice(int s) const { return slices[static_cast<std::size_t>(s)]; }   ///< @brief Slice @p s, which is not checked.
    /// @brief The slice holding @p frame.
    int sliceAt(std::size_t frame) const;
    /// @brief Cut the slice holding @p frame there. @return the new slice (the later half), or -1.
    int cut(std::size_t frame);
    /// @brief Join slice @p s with the next.
    void join(int s);
    /// @brief Move the cut at slice @p s's start (s > 0) to @p frame, between its neighbours'.
    void move(int s, std::size_t frame);
    /// @brief The whole sample as one slice again (locks kept on it from the first).
    void clear();
    /// @brief @p parts slices of one length (1 to 64), each cut moved to a zero crossing near it.
    void chopEqual(int parts);
    /// @brief At the hits found (LoopFiles' onsets), @p sensitivity 0..1.
    void chopTransients(float sensitivity);
    /// @brief Every @p beatsEach beats of the sample's own.
    void chopGrid(double beatsEach);
    /// @brief @p frame moved onto the nearest zero crossing within 2 ms.
    std::size_t zeroCrossing(std::size_t frame) const;

    // --- the settings ----------------------------------------------------------------------------
    /// @brief A field as it plays: slice @p s's (its own or the sample's), or the sample's (@p s -1).
    float value(int s, int field) const;
    /// @brief Set a field of the sample (@p s -1), or of slice @p s, which locks it.
    void set(int s, int field, float v);
    /// @brief Whether slice @p s has a value of its own for @p field; false for the sample (-1).
    bool locked(int s, int field) const { return s >= 0 && s < count() && ((slice(s).lock >> field) & 1u); }
    void unlock(int s, int field);   ///< @brief Give the field back to the sample.
    void unlockAll(int s);   ///< @brief Give every field of slice @p s back.

    int baseNote() const { return kit.baseNote; }   ///< @brief The MIDI note slice 0 is on, 0 to 127; with @ref chromatic, the one that plays at pitch.
    void setBaseNote(int n);   ///< @brief Set it; brought within the range.
    bool chromatic() const { return kit.keyMode == cell::keysChromatic; }   ///< @brief Whether the keys play one slice at pitches, not a slice each.
    /// @brief Turn that on or off, @p slice being the one the keys then play.
    void setChromatic(bool on, int slice);
    int chromaticSlice() const { return kit.chromaticSlice; }   ///< @brief The slice they play then.
    float gain() const { return kit.gain; }   ///< @brief The kit's level, linear.
    void setGain(float g);   ///< @brief Set it, 0 to 4.
    float velocity() const { return kit.velocity; }   ///< @brief How much the key's velocity sets the level, 0 to 1.
    void setVelocity(float v);   ///< @brief Set it, 0 to 1.
    /// @brief The key slice @p s plays on (-1 beyond the keys).
    int noteOf(int s) const;

    // --- playing ---------------------------------------------------------------------------------
    void play(int s, bool down);   ///< @brief Slice @p s's key down or up (from the screen).
    void audition(bool on);        ///< @brief The whole sample from its start, or stopped.
    /// @brief Where AUDITION is, in frames (-1: not playing).
    double auditionFrame() const;
    /// @brief What each voice plays now: its slice and frame (slice -1: silent).
    void voices(std::array<int, cell::slicerVoices>& slice, std::array<double, cell::slicerVoices>& frame) const;

    /// @brief Hand the kit to the cell when it changed or the cell is new. Every frame.
    void poll();
    /// @brief Bumped by every change (to save it).
    unsigned int version() const { return changes; }
    /// @brief Bumped by every new sample.
    unsigned int sampleVersion() const { return samples; }
    /// @brief The kit as last saved or loaded is this one (@p version, @p sample: as above).
    void markSaved() { savedChanges = changes, savedSamples = samples; }
    bool unsaved() const { return changes != savedChanges; }   ///< @brief Whether anything changed since @ref markSaved.
    bool sampleUnsaved() const { return samples != savedSamples; }   ///< @brief Whether the sample is another since then.

    // --- files -----------------------------------------------------------------------------------
    /// @brief The kit into folder @p dir: kit.json, and sample.wav unless @p withSample is false
    ///        (it is there already).
    bool save(const std::string& dir, std::string& error, bool withSample = true) const;
    /// @brief The kit from @p dir, read at @p rate.
    bool load(const std::string& dir, unsigned int rate, std::string& error);

private:
    void defaults();
    void changed() { ++changes, kitDirty = true; }
    Slice fresh(std::uint32_t start, std::uint32_t end) const;
    void publishKit(cell::SlicerPort& port, std::uint32_t bank);

    SlicerCell& cell;
    std::shared_ptr<Looper::Loop> sample;
    unsigned int sampleRate = 48000;
    cell::Kit kit{};                 ///< its settings (the slices are below)
    std::vector<Slice> slices;
    unsigned int changes = 0, samples = 0, savedChanges = 0, savedSamples = 0;
    bool kitDirty = true, sampleDirty = false;
    const void* wroteTo = nullptr;   ///< the memory last written (a new host's is new)
    std::uint32_t bank = 0;          ///< the bank the kit last named
};
