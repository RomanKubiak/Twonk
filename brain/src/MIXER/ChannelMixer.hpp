#pragma once

#include "ExternalLoop.hpp"
#include "AUDIO/LevelMeter.hpp"
#include "99E/Rack99.hpp"
#include "DRUMS/Sequencer.hpp"
#include "CELLS/Synths.hpp"

#include <cstdint>
#include <memory>
#include <string>

/// @brief The parameter prefix of mixer track @p track: "track.3" for the sequencer's, "tb303.1"
///        for a 303's (whose LEVEL, PAN and MUTE are its fader, pan and cut).
inline std::string mixerTrackOwner(int track)
{
    if (const int out = track - Sequencer::poolSize - 72 - synths::moreTracks; out >= 0) {   // the drum machines' outputs
        if (out >= drm::lateOut && out < drm::lateOut + e99::outs) return std::string(e99::prefix) + ".out" + std::to_string(out - drm::lateOut + 1);   // the 99€ page's, among them
        if (const int lama = out - drm::outCount - e99::outs; lama >= 0)   // the Acid Lamas, after all of them, then the VCS3s, the MANGLERs and the AVRs
            return synths::owner(synths::lama + lama / synths::each, lama % synths::each);
        const int own = out < drm::lateOut ? out : out - e99::outs, m = drm::machineOfOut(own);
        return std::string(drm::list[m].id) + "." + drm::list[m].outs[own - drm::firstOut[m]].id;
    }
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 16 + 8 + 1 + 1) {   // the synths past the first of each kind
        const synths::Id s = synths::moreAt(track - Sequencer::poolSize - 72 + 1);
        return synths::owner(s.kind, s.index);
    }
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 16 + 8 + 1)   // the POLY page's synth, after the GAME
        return "poly." + std::to_string(track - Sequencer::poolSize - 71 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 16 + 8)   // the strip's GAME, after the groups
        return "game." + std::to_string(track - Sequencer::poolSize - 70 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 16)   // the groups, after the twonk mixer's channels
        return "group." + std::to_string(track - Sequencer::poolSize - 62 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1)   // the twonk mixer's channels, after the SLICER
        return "mxr." + std::to_string(track - Sequencer::poolSize - 46 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1 + 1)   // the LOOP page's SLICER, after the Laika
        return "slicer." + std::to_string(track - Sequencer::poolSize - 45 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1 + 1)   // the Laika, after the PIF
        return "laika." + std::to_string(track - Sequencer::poolSize - 44 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1 + 1)   // the PIF, after the Wasp
        return "pif." + std::to_string(track - Sequencer::poolSize - 43 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1 + 1)   // the Wasp, after PARTIALS
        return "wasp." + std::to_string(track - Sequencer::poolSize - 42 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2 + 1)   // PARTIALS, after the MC-202
        return "partials." + std::to_string(track - Sequencer::poolSize - 41 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2 + 2)   // the MC-202, after the Pro-Ones
        return "mc202." + std::to_string(track - Sequencer::poolSize - 40 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16 + 2)   // the Pro-Ones, after the drones
        return "proone." + std::to_string(track - Sequencer::poolSize - 38 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8 + 16)   // the drones, after the inputs
        return "drone." + std::to_string(track - Sequencer::poolSize - 36 + 1);
    if (track >= Sequencer::poolSize + 4 + 8 + 8)   // the audio inputs, after the CHIP slots: by first channel
        return "in." + std::to_string(track - Sequencer::poolSize - 20 + 1);
    if (track >= Sequencer::poolSize + 4 + 8)   // the CHIP slots, after the racks
        return "chip." + std::to_string(track - Sequencer::poolSize - 12 + 1);
    if (track >= Sequencer::poolSize + 4)   // the looper's racks, after the 303s
        return "loop." + std::to_string(track - Sequencer::poolSize - 4 + 1);
    return track >= Sequencer::poolSize ? "tb303." + std::to_string(track - Sequencer::poolSize + 1) : "track." + std::to_string(track);
}

/// @file ChannelMixer.hpp
/// @brief The audio side of the mixer: per-track inserts, faders, meters, sends and buses.

/// @brief Mixes the tracks into the output, through their insert effects and the send buses.
///
/// A track's signal: inserts -> fader (gain and pan) -> meter -> output, and post-fader to each
/// send bus. A bus: inserts -> level -> meter -> output. The sum then goes through the master
/// inserts. The input has inserts of its own, run on the capture thread. The setters are safe from any thread;
/// @ref beginBlock, @ref addTrack and @ref endBlock run on the audio thread and do not allocate.
class ChannelMixer {
public:
    static constexpr int tb303Tracks = 4;                                 ///< The 303s' own tracks, after the pool.
    static constexpr int loopTracks = 8;                                  ///< The looper's racks' tracks, after the 303s.
    static constexpr int chipTracks = 8;                                  ///< The CHIP slots' tracks, after the racks.
    /// @brief The audio inputs' tracks, after the CHIP slots: one per input channel, a mono strip
    ///        each, or a stereo strip for a linked pair (on the pair's first channel's track).
    static constexpr int inputTracks = 16;   // the US-16x08's sixteen
    static constexpr int maxInputChannels = inputTracks;   ///< input channels carried from the capture side
    static constexpr int droneTracks = 2;   ///< The drone synths' tracks, after the inputs.
    static constexpr int proOneTracks = 2;  ///< The Pro-One's track (the ACID page), after the drones; the first two (synthTrack has the rest).
    static constexpr int mc202Tracks = 1;   ///< The MC-202's track (the ACID page), after the Pro-Ones.
    static constexpr int partialsTracks = 1;   ///< PARTIALS' track (the DRONE page's additive synth), after the MC-202.
    static constexpr int waspTracks = 1;   ///< The Wasp's track (the ACID page), after PARTIALS.
    static constexpr int pifTracks = 2;    ///< The PIF's track and the Laika's (the ACID page), after the Wasp.
    static constexpr int slicerTracks = 1; ///< The LOOP page's SLICER, after the Laika.
    static constexpr int mxrTracks = 16;   ///< The twonk mixer's channels (MixerLink), after the Laika: inputs past the interface's.
    static constexpr int inputStrips = inputTracks + mxrTracks;   ///< Every audio input: the interface's, then the mixer's.
    /// @brief The groups, after the mixer's channels: a strip of their own each, that the tracks
    ///        put in it are summed into (after their faders) in place of going to their output.
    static constexpr int groupTracks = 8;
    static constexpr int gameTracks = 1;   ///< The strip's GAME, its sound effects, after the groups.
    static constexpr int polyTracks = 1;   ///< The POLY page's first synth.
    static constexpr int moreSynthTracks = synths::moreTracks;   ///< The ACID and POLY pages' synths past the first of each kind (@ref synthTrack).
    static constexpr int machineTracks = drm::lateOut;   ///< The drum machines' outputs (DrumMachines.hpp) that were there before the 99€ page's.
    static constexpr int rackTracks = e99::outs;   ///< The 99€ page's outputs (Rack99.hpp).
    static constexpr int lateMachineTracks = drm::outCount - drm::lateOut;   ///< The later drum machines' outputs, after the 99€ page's.
    static constexpr int lamaTracks = synths::each;   ///< The ACID page's Acid Lamas, after those.
    static constexpr int vcs3Tracks = synths::each;   ///< Its VCS3s, after those.
    static constexpr int manglerTracks = synths::each;   ///< Its MANGLERs, after those.
    static constexpr int avrTracks = synths::each;   ///< Its AVRs: the very last tracks.
    static constexpr int trackCount = Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + droneTracks + proOneTracks + mc202Tracks + partialsTracks + waspTracks + pifTracks + slicerTracks + mxrTracks + groupTracks + gameTracks + polyTracks + moreSynthTracks + machineTracks + rackTracks + lateMachineTracks + lamaTracks + vcs3Tracks + manglerTracks + avrTracks;  ///< The pool, the 303s, the racks, the chips, the inputs, the drones, the Pro-Ones, the MC-202, PARTIALS, the Wasp, the PIF, the Laika, the mixer's channels, the groups, the GAME, the POLY page's synth, the further synths.
    /// @name Where the synths with one track of their own are
    /// The mixer track of each, and whether a track is it.
    /// @{
    static constexpr int waspTrack() { return Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + droneTracks + proOneTracks + mc202Tracks + partialsTracks; }
    static constexpr int pifTrack() { return waspTrack() + waspTracks; }
    static constexpr int laikaTrack() { return pifTrack() + 1; }
    static constexpr int slicerTrack() { return pifTrack() + pifTracks; }
    static constexpr bool isSlicerTrack(int track) { return track == slicerTrack(); }
    static constexpr int partialsTrack() { return Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + droneTracks + proOneTracks + mc202Tracks; }
    static constexpr bool isPartialsTrack(int track) { return track == partialsTrack(); }
    static constexpr int mc202Track() { return Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + droneTracks + proOneTracks; }
    static constexpr bool isMc202Track(int track) { return track == mc202Track(); }
    /// @}
    /// @brief The mixer track of Pro-One @p index (of the first two).
    static constexpr int proOneTrack(int index) { return Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + droneTracks + index; }
    /// @brief The mixer track of drone @p index.
    static constexpr int droneTrack(int index) { return Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + inputTracks + index; }
    /// @brief Whether mixer track @p track is a drone's.
    static constexpr bool isDroneTrack(int track) { return track >= droneTrack(0) && track < droneTrack(0) + droneTracks; }
    /// @brief The mixer track of CHIP slot @p slot.
    static constexpr int chipTrack(int slot) { return Sequencer::poolSize + tb303Tracks + loopTracks + slot; }
    /// @brief Whether mixer track @p track is a CHIP slot's.
    static constexpr bool isChipTrack(int track) { return track >= chipTrack(0) && track < chipTrack(0) + chipTracks; }
    /// @brief The mixer track of the twonk mixer's channel @p channel (0-based).
    static constexpr int mxrTrack(int channel) { return slicerTrack() + slicerTracks + channel; }
    /// @brief Whether mixer track @p track is one of the twonk mixer's channels.
    static constexpr bool isMxrTrack(int track) { return track >= mxrTrack(0) && track < mxrTrack(0) + mxrTracks; }
    /// @brief The mixer track of group @p group (0-based).
    static constexpr int groupTrack(int group) { return mxrTrack(0) + mxrTracks + group; }
    /// @brief Whether mixer track @p track is a group's.
    static constexpr bool isGroupTrack(int track) { return track >= groupTrack(0) && track < groupTrack(0) + groupTracks; }
    /// @brief The mixer track of the strip's GAME.
    static constexpr int gameTrack() { return groupTrack(0) + groupTracks; }
    /// @brief Whether mixer track @p track is the GAME's.
    static constexpr bool isGameTrack(int track) { return track == gameTrack(); }
    /// @brief The mixer track of the POLY page's first synth.
    static constexpr int polyTrack() { return gameTrack() + gameTracks; }
    /// @brief The mixer track of a synth that comes and goes (Synths.hpp): instance @p index of synths::Kind @p kind.
    static constexpr int synthTrack(int kind, int index)
    {
        if (kind == synths::lama) return trackCount - avrTracks - manglerTracks - vcs3Tracks - lamaTracks + index;
        if (kind == synths::vcs3) return trackCount - avrTracks - manglerTracks - vcs3Tracks + index;
        if (kind == synths::mangler) return trackCount - avrTracks - manglerTracks + index;
        if (kind == synths::avr) return trackCount - avrTracks + index;
        if (kind == synths::proOne && index < proOneTracks) return proOneTrack(index);
        if (index > 0) return polyTrack() + polyTracks + synths::moreOf(kind, index) - 1;
        return kind == synths::wasp ? waspTrack() : kind == synths::pif ? pifTrack() : kind == synths::laika ? laikaTrack() : polyTrack();
    }
    /// @brief The mixer track of output @p out of drum machine @p machine.
    static constexpr int machineTrack(int machine, int out) { return firstMachineTrack() + drm::firstOut[machine] + out + (drm::firstOut[machine] >= drm::lateOut ? rackTracks : 0); }
    /// @brief The first mixer track of the drum machines' outputs.
    static constexpr int firstMachineTrack() { return trackCount - avrTracks - manglerTracks - vcs3Tracks - lamaTracks - lateMachineTracks - rackTracks - machineTracks; }
    /// @brief The drum machine whose output track @p track is, -1: none's.
    static constexpr int machineOf(int track)
    {
        const int out = track - firstMachineTrack();
        if (out < 0 || track >= trackCount - avrTracks - manglerTracks - vcs3Tracks - lamaTracks || rackOutOf(track) >= 0) return -1;
        return drm::machineOfOut(out < drm::lateOut ? out : out - rackTracks);
    }
    /// @brief The mixer track of output @p out (from 0) of the 99€ page's rack.
    static constexpr int rackTrack(int out) { return trackCount - avrTracks - manglerTracks - vcs3Tracks - lamaTracks - lateMachineTracks - rackTracks + out; }
    /// @brief Which of the rack's outputs mixer track @p track is, -1: none.
    static constexpr int rackOutOf(int track) { return track >= rackTrack(0) && track < rackTrack(rackTracks) ? track - rackTrack(0) : -1; }
    /// @brief The synth of Synths.hpp whose mixer track @p track is; its kind is -1 when it is none's.
    static constexpr synths::Id synthOf(int track)
    {
        for (int k = 0; k < synths::kinds; ++k)
            for (int i = 0; i < synths::each; ++i)
                if (synthTrack(k, i) == track) return {k, i};
        return {};
    }
    /// @brief The mixer track of the input strip starting on channel @p channel (0-based; from
    ///        @ref inputTracks up the twonk mixer's).
    static constexpr int inputTrack(int channel)
    {
        return channel >= inputTracks ? mxrTrack(channel - inputTracks) : Sequencer::poolSize + tb303Tracks + loopTracks + chipTracks + channel;
    }
    /// @brief Whether mixer track @p track is an input's (the mixer's channels too).
    static constexpr bool isInputTrack(int track) { return (track >= inputTrack(0) && track < inputTrack(0) + inputTracks) || isMxrTrack(track); }
    /// @brief The input channel (0-based, as @ref inputTrack takes it) of input track @p track.
    static constexpr int inputOf(int track) { return isMxrTrack(track) ? track - mxrTrack(0) + inputTracks : track - inputTrack(0); }
    // (inputTracks is declared below droneTrack's users; the constants are all compile-time)
    /// @brief Whether input channel @p channel (of @p channels) starts a strip, as @p links
    ///        (bit p: channels 2p and 2p+1 linked) say; @p stereo whether it is a linked pair.
    static constexpr bool inputStrip(int channel, int channels, unsigned links, bool& stereo)
    {
        stereo = false;
        if (channel < 0 || channel >= channels || channel >= inputTracks) return false;
        const int pair = channel / 2;
        const bool linked = ((links >> pair) & 1u) != 0 && pair * 2 + 1 < channels;
        if (linked && channel % 2 == 1) return false;   // the second of a linked pair: in its first's strip
        stereo = linked;
        return true;
    }
    /// @brief The mixer track of looper rack @p rack.
    static constexpr int loopTrack(int rack) { return Sequencer::poolSize + tb303Tracks + rack; }
    /// @brief Whether mixer track @p track is a 303's.
    static constexpr bool isTb303Track(int track) { return track >= Sequencer::poolSize && track < Sequencer::poolSize + tb303Tracks; }
    /// @brief Whether mixer track @p track is a looper rack's.
    static constexpr bool isLoopTrack(int track) { return track >= Sequencer::poolSize + tb303Tracks && track < Sequencer::poolSize + tb303Tracks + loopTracks; }
    /// @brief The mixer track of 303 @p voice.
    static constexpr int tb303Track(int voice) { return Sequencer::poolSize + voice; }
    static constexpr int insertCount = 8;  ///< Insert slots per track, bus, the master and the input (an empty one costs nothing).
    static constexpr int busCount = 4;     ///< Send buses (A-D).
    /// @brief First slot of the channel strips: an EQ and a compressor on every bus and the master.
    static constexpr int stripBase = (trackCount + busCount + 2) * insertCount;
    /// @brief Slots in all: the inserts of the tracks, buses, master and input, then the strips
    ///        (the buses', the master's, then every track's).
    static constexpr int slotCount = stripBase + (busCount + 1 + trackCount) * 2;

    /// @brief Slot number of insert @p insert of track @p track.
    static constexpr int trackSlot(int track, int insert) { return track * insertCount + insert; }
    /// @brief Slot number of insert @p insert of bus @p bus.
    static constexpr int busSlot(int bus, int insert) { return (trackCount + bus) * insertCount + insert; }
    /// @brief Slot number of master insert @p insert.
    static constexpr int masterSlot(int insert) { return (trackCount + busCount) * insertCount + insert; }
    /// @brief Slot number of input insert @p insert.
    static constexpr int inputSlot(int insert) { return (trackCount + busCount + 1) * insertCount + insert; }
    /// @brief Slot of a channel strip stage: @p owner is a bus, busCount for the master, or a
    ///        track's @ref trackStripOwner; @p stage 0 EQ, 1 compressor.
    static constexpr int stripSlot(int owner, int stage) { return stripBase + owner * 2 + stage; }
    /// @brief The strip owner of track @p track (its EQ and compressor, after its inserts).
    static constexpr int trackStripOwner(int track) { return busCount + 1 + track; }
    /// @brief The effect a strip slot runs when switched on (fx::eq or fx::comp).
    static int stripType(int slot);

    ChannelMixer();
    ~ChannelMixer();
    ChannelMixer(const ChannelMixer&) = delete;
    ChannelMixer& operator=(const ChannelMixer&) = delete;

    void setSampleRate(unsigned int rate);  ///< @brief While the audio device is stopped.

    void setMix(int track, float gainLeft, float gainRight);   ///< @brief A track's fader and pan.
    static constexpr int maxOutputs = 8;   ///< the interface's outputs a track or bus can go to directly
    static constexpr int mxrOutputs = 16;   ///< the twonk mixer's channels from the core (its strips 17 - 32)
    /// @brief Where a track's signal goes after its fader: 0 the master, 1 - 8 output 1 - 8 alone
    ///        (mono), 9 - 12 the pairs 1/2, 3/4, 5/6, 7/8; then the twonk mixer's: 13 - 28
    ///        its channels 1 - 16 alone, 29 - 36 its pairs. Any thread.
    void setTrackOut(int track, int code);
    void setBusOut(int bus, int code);   ///< @brief The same for a send bus's return.
    /// @brief This block's direct outputs, @ref maxOutputs interleaved, or null when nothing went
    ///        to one. Audio thread, after @ref endBlock.
    const float* directOut() const;
    /// @brief The same for the twonk mixer's channels, @ref mxrOutputs interleaved.
    const float* mxrOut() const;
    /// @brief The names of the output choices: "MASTER", "OUT 1" .. "OUT 8", "OUT 1/2" ... "MXR 1" ... "MXR 1/2" ...
    static const char* outName(int code);
    static constexpr int mxrCode = 1 + maxOutputs + maxOutputs / 2;       ///< the first of the mixer's channels
    static constexpr int mxrPairCode = mxrCode + mxrOutputs;              ///< ... and of its pairs
    static constexpr int outCodes = mxrPairCode + mxrOutputs / 2;   ///< how many output codes there are
    /// @brief Keep strip @p target's signal each block for the looper - after its inserts and
    ///        its EQ / compressor, before its fader (a bus: trackCount + bus, before its level);
    ///        -1 keeps none. Any thread.
    void setCapture(int target);
    /// @brief Meter strip @p target before and after its inserts: a track, trackCount + bus,
    ///        trackCount + busCount for the mix, one past that for the input; -1 none. Any thread.
    void setWatch(int target);
    /// @brief The watched strip's level before (@p post false) or after its inserts. Any thread.
    LevelMeter::Reading watchLevel(bool post) const;
    /// @brief This block's kept signal (silence when the strip made none). Audio thread, after
    ///        the tracks and @ref endBlock.
    const float* captureLeft() const;
    const float* captureRight() const;   ///< @brief ... its right side.
    /// @brief ... and as it was before its inserts (its effects).
    const float* captureDryLeft() const;
    const float* captureDryRight() const;   ///< @brief ... its right side.
    /// @brief A track's input trim, before its inserts; negative turns its phase over.
    void setTrim(int track, float gain);
    LevelMeter::Reading level(int track) const;                ///< @brief A track's post-fader level.
    void setSend(int track, int bus, float gain);              ///< @brief A track's send to a bus.
    /// @brief Whether a track's send to a bus takes its signal before its fader (PRE) - else after it.
    void setSendPre(int track, int bus, bool pre);
    /// @brief Put track @p track in group @p group (0-based; -1: none). A group's own track can't
    ///        be put in one. Any thread.
    void setTrackGroup(int track, int group);
    void setBusLevel(int bus, float gain);                     ///< @brief A bus's return level.
    LevelMeter::Reading busLevel(int bus) const;               ///< @brief A bus's level.
    /// @brief The input's fader, pan and mute as two gains; 0, 0 keeps it out of the mix.
    void setInputMix(float gainLeft, float gainRight);
    void setInputSend(int bus, float gain);                    ///< @brief The input's send to a bus.
    void setMasterLevel(float gain);                           ///< @brief The master fader, after the master's effects.
    void setInsertType(int slot, int type);                    ///< @brief An insert's effect (fx::Type).
    void setInsertParam(int slot, int param, float value);     ///< @brief One of an insert's values.
    static constexpr int externalLoops = 8;   ///< EXTERNAL inserts at one time; a slot beyond them passes its signal.
    /// @brief The loop of the EXTERNAL insert in slot @p slot, or null. Control thread, as @ref setInsertType.
    external::Loop* externalLoop(int slot);
    /// @brief Channel @p channel (0-based) of the twonk mixer this block, for the EXTERNAL inserts that
    ///        return there: they have it in the next block. Audio thread.
    void keepLinkInput(int channel, const float* data, unsigned int frames);
    /// @brief Modulate value @p param of slot @p slot by @p depth times @p source for the next block
    ///        (the core's LFOs and envelopes; see fx::Slot::setMod). Audio thread.
    void setSlotMod(int slot, int param, float depth, const float* source);
    /// @brief Track @p track's mono signal after its inserts, before its fader, this block or the
    ///        last - for a cell reading it as its sidechain. Asking for it makes it kept. Audio thread.
    const float* sidechain(int track);
    /// @brief The tracks' names as the screens give them ("TRK 4", "303-1", "IN 1"...).
    static std::string trackName(int track);
    /// @brief An input strip's name by its first channel (0-based): "IN 1", or "IN 7-8" for a linked pair; "MXR 1" the twonk mixer's.
    static std::string inputStripName(int channel, bool stereo)
    {
        const bool mxr = channel >= inputTracks;
        const int first = mxr ? channel - inputTracks : channel;
        return (mxr ? "MXR " : "IN ") + std::to_string(first + 1) + (stereo ? "-" + std::to_string(first + 2) : std::string());
    }
    /// @brief A slot's compressor gain reduction over the last block, in dB. Any thread.
    float reduction(int slot) const;

    /// @brief Start a block: clear the buses. Audio thread.
    void beginBlock(unsigned int frames);
    /// @brief This block's input, left and right, after @ref beginBlock. Audio thread.
    const float* inputLeft() const;
    const float* inputRight() const;   ///< @brief ... its right side.
    /// @brief ... as it was before the input's effects. Audio thread.
    const float* inputDryLeft() const;
    const float* inputDryRight() const;   ///< @brief ... its right side.
    /// @brief This block's input channel @p channel (0-based; silence past the device's). Audio thread.
    const float* inputChannel(int channel) const;
    /// @brief How many channels the input device gives (0 until it has given any). Any thread.
    int inputChannels() const;
    /// @brief Whether a silent block of @p track would change nothing: no effect running, no input
    ///        modulation, its meter at rest. A source may then skip rendering it at all. Audio thread.
    bool restsWhenSilent(int track) const;
    /// @brief Process a track's stereo block (in place) and add it to @p output and the buses. Audio thread.
    void addTrack(int track, float* left, float* right, unsigned int frames, float* output, unsigned int channels);
    /// @brief Add this block's input to @p output and the buses, through its fader and sends.
    ///        Audio thread, after @ref beginBlock and before @ref endBlock.
    void addInput(float* output, unsigned int frames, unsigned int channels);
    /// @brief Process the buses and add them to @p output. Audio thread.
    void endBlock(float* output, unsigned int frames, unsigned int channels);
    /// @brief What the last @ref endBlock ran, for the profile: bits 0-3 the buses that ran, bit 8 on
    ///        the groups that ran. Any thread.
    std::uint32_t lastRun() const;
    /// @brief Run the master inserts over the interleaved mix, in place, then its fader. Audio
    ///        thread, after @ref endBlock.
    void processMaster(float* output, unsigned int frames, unsigned int channels);
    /// @brief Run the input inserts over the interleaved input into @p output. Capture thread.
    /// @return @c false (and @p output untouched) when the input has no effect, so the caller can use the input as it is.
    bool processInput(const float* input, float* output, unsigned int frames, unsigned int channels);

    /// @brief Hand the (processed) input to the playback side, for the step modulation. Capture thread.
    /// @param input the processed input, interleaved.
    /// @param dry the input before its effects (null: the same), its first two kept for the looper.
    /// @param frames the block's length; frames the playback side has no room for are dropped.
    /// @param channels how many channels @p input and @p dry have; the first @ref maxInputChannels are carried.
    void pushInput(const float* input, const float* dry, unsigned int frames, unsigned int channels);
    /// @brief Start (@p on) or end the input modulation of a track at @p frame of this block. Audio
    ///        thread, before the track's @ref addTrack. An end only applies to the start with the
    ///        same @p id, so the end of one step cannot cut the next step's modulation short.
    /// @param mode  Track::Step::inputMod (1 ring L, 2 ring R, 3 AM L, 4 AM R).
    /// @param track the track modulated.
    /// @param on true starts the modulation, false ends it.
    /// @param depth how deep, in [0, 1].
    /// @param id the step's tag, matching an end to its start.
    /// @param frame the frame within this block it takes effect at.
    void inputMod(int track, bool on, int mode, float depth, unsigned int id, unsigned int frame);

private:
    struct Impl;                 ///< Slots, gains, meters and bus buffers.
    std::unique_ptr<Impl> impl;  ///< Opaque state.
};
