#pragma once

#include <cstdint>
#include <string>

class Parameters;
class SamplePacks;
class Sequencer;
class ModMatrix;
class Seq1601;
class SynthPatches;
class SynthPlayer;
class VideoControl;

/// @file Session.hpp
/// @brief The whole instrument state as text: what a session file holds.

/// @brief Converts the live state to and from the session body text.
///
/// The body is one record per line and unknown records are skipped, so newer files still open in
/// older builds:
///
///     page 0
///     param track.0.sample.cutoff 0.5      any parameter, by id
///     machine 0 tr808                      a track's machine and sound, by name, so saves
///     sound 0 kick                         survive packs being added or removed
///     step 0 4 on level=0.5 ratchet=3      only steps that are on or have their own settings
///     v shader=hex.frag                    visualizer routing (see VideoControl)
///     roll 0 16 2 0                        a synth voice's length, division and mute
///     note 0 4 60 2 100                    one note: voice, step, pitch, length, velocity
///     glide 0 4 100 60 60.5 61 62          a drawn note: voice, step, velocity, then one
///                                          pitch per step, which may be between semitones
///     patch 0 19 32768                     a synth parameter: voice (g = global), id, wire value
///     seq 8 2 0 0 0 0 0 0                  the step sequencer: length, division, notes,
///                                          gate bus, voice, layout, order, bus-3 mode
///     seqrow 0 2 14 1.00 0.5 0.5 ...       a row: index, destination, parameter, amount, 8 voltages
///     seqgate 0 1101001011010010           a gate bus and its sixteen stages
///     pool 96                              the pool the mixer's track and slot numbers count in
///     arp 44 on=1 latch=0 sync=1 step=1/8T hz=8 mode=UP oct=2 scale=INDIAN/DESH
///                                          a keyboard's arpeggiator: its engine's number, or
///                                          its CTRLR instance's key (see KeyArp::capture)
///     drumtab tr909 48,49,50 TR-909        a DRUMS kit tab: its pack (- custom), tracks, name
///
/// Runs on the control thread.
class Session {
public:
    /// @brief Construct over the state it reads and writes (none owned).
    Session(Sequencer& sequencer, Parameters& params, SamplePacks& packs, VideoControl& video,
            SynthPlayer& synth, SynthPatches& patches, Seq1601& seq);

    /// @brief The current state as body text.
    std::string capture();

    /// @brief Get the state if it changed since the last @ref mark, @ref apply or successful call.
    /// @param[out] body The body text when changed.
    /// @return @c true if @p body was filled.
    bool captureIfChanged(std::string& body);

    /// @brief Treat the current state as already saved.
    void mark();

    /// @brief Replace the live state with @p body.
    void apply(const std::string& body);

    /// @brief Start clean: no sampler or drum synth tracks, every parameter at its default
    /// (the tempo apart), the synth patches, rolls and 1601 as they start.
    void applyEmpty();
    /// @brief The odyssey patch lines the last session applied had: an old session's, whose
    ///        patches the App brings across to the CTRLR page's ODDY instances.
    int legacyPatchLines() const { return patchLines; }

    /// @brief Keep the MOD screen's routes in the session too (not owned; may be null).
    void setModMatrix(ModMatrix* matrix) { mods = matrix; }
    /// @brief The 303s' pattern banks, kept with the session (not owned).
    void setTb303Bank(class Tb303Bank* bank) { tb303 = bank; }
    /// @brief The MC-202's sequence, kept with the session (not owned).
    void setMc202(class Mc202* m) { mc202 = m; }
    /// @brief The DRUMS screen's kit tabs, kept with the session (not owned).
    void setDrumTabs(class DrumTabs* tabs) { drumTabs = tabs; }
    /// @brief The mixer groups' names (ChannelMixer::groupTracks of them; "" the default), saved as
    ///        "groupname N text" records. Not owned.
    void setGroupNames(std::string* names) { groupNames = names; }
    /// @brief The X/Y pad's recorded take, kept as an "xyrec" record (not owned).
    void setXyPad(class XyPad* pad) { xyPad = pad; }

private:
    std::string captureCore() const;  ///< @brief Everything except the visualizer routing.
    /// @brief An older file's mixer numbers (from before the pool grew to 96 tracks - @p pooled - or
    ///        before the twonk mixer's tracks) in today's:
    ///        the mod routes' effect slots.
    void growMixer(bool pooled, int oldMixerTracks, bool pifMissing);
    std::string captureVideo();       ///< @brief The visualizer routing as `v` lines.

    std::string captureSynth() const;   ///< @brief The synth rolls and patches as records.
    /// @brief A step sequencer as records whose kinds start with @p prefix ("seq", "seq2").
    std::string captureSeq(const Seq1601& s, const std::string& prefix) const;

    Sequencer& sequencer;  ///< Tracks and steps (not owned).
    Parameters& params;    ///< Parameters (not owned).
    SamplePacks& packs;    ///< Machine/sound names (not owned).
    VideoControl& video;   ///< Visualizer routing (not owned).
    SynthPlayer& synth;    ///< The synth voices' piano rolls (not owned).
    SynthPatches& patches; ///< The odyssey patches (not owned).
    int patchLines = 0;    ///< see legacyPatchLines
    Seq1601& seq;          ///< The first step sequencer (not owned).
    Seq1601* seq2 = nullptr;   ///< The second, saved as seq2 records (not owned).
public:
    /// @brief The second 1601, kept in the file beside the first.
    void setSecondSequencer(Seq1601* s) { seq2 = s; }
private:
    ModMatrix* mods = nullptr;  ///< The modulation routes, if the app has them (not owned).
    class Tb303Bank* tb303 = nullptr;   ///< The 303s' patterns, if the app has them (not owned).
    class Mc202* mc202 = nullptr;       ///< The MC-202's sequence, if the app has it (not owned).
    class DrumTabs* drumTabs = nullptr; ///< The kit tabs, if the app has them (not owned).
    std::string* groupNames = nullptr;  ///< The mixer groups' names, if the app has them (not owned).
    class XyPad* xyPad = nullptr;       ///< The X/Y pad, if the app has it (not owned).
    std::string lastCore;  ///< @ref captureCore at the last mark.
    std::uint64_t lastVideoEdits = 0;  ///< The visualizer's edit count at the last mark.
};
