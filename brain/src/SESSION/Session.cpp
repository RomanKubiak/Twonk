#include "Session.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "DRUMS/DrumTabs.hpp"
#include "NOTES/KeyArp.hpp"
#include "POLY/PolySeq.hpp"

#include "ACID/MC202/Mc202.hpp"
#include "ACID/PROONE/ProOneSession.hpp"
#include "ACID/TB303/Tb303Bank.hpp"
#include "MOD/XyPad.hpp"
#include "MIXER/Effects.hpp"

#include "CORE/Parameters.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "MOD/ModMatrix.hpp"
#include "DRUMS/Sequencer.hpp"
#include "CTRLR/SynthPatches.hpp"
#include "ROLL/SynthPlayer.hpp"
#include "VJ/VideoControl.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

/// @file Session.cpp
/// @brief A session as text, written and read back.

namespace {

/// @brief Set a parameter only when it differs: a machine or filter write reloads the track's SFZ.
void setIfChanged(Parameter& param, float value)
{
    if (param.value() != value)
        param.set(value);
}

/// @brief A number as the session writes them: short, and read back exactly.
std::string formatValue(float value)
{
    char number[32];
    std::snprintf(number, sizeof number, "%g", static_cast<double>(value));
    return number;
}

void appendField(std::string& out, const char* key, float value)
{
    char field[32];
    std::snprintf(field, sizeof field, " %s=%g", key, static_cast<double>(value));
    out += field;
}

std::string trackId(int track, const char* suffix)
{
    return "track." + std::to_string(track) + suffix;
}

/// @brief The track a parameter id belongs to ("track.12.level" -> 12), or -1.
int trackOfId(const std::string& id)
{
    if (id.compare(0, 6, "track.") != 0)
        return -1;
    const std::size_t dot = id.find('.', 6);
    return dot == std::string::npos ? -1 : std::atoi(id.c_str() + 6);
}

constexpr const char* laneNames[Sequencer::kindCount] = {"sampler", "drumsynth", "midi", "machine"};

/// @brief A file without a "pool" record is from the 48-track pool (before the sampler tracks
///        after the MIDI ones). Every mixer track past the pool sat that much lower then.
constexpr int oldPool = 48;
constexpr int poolGrowth = Sequencer::poolSize - oldPool;
/// @brief The tracks of a file from before there could be more than one of a synth (Synths.hpp): theirs are
///        the very last, so no track moved for them, but the effect slots past the tracks counted that much less.
constexpr int preSynthsTrackCount = ChannelMixer::firstMachineTrack() - ChannelMixer::moreSynthTracks;
/// @brief ... and of one from before the drum machines' outputs, after all of those: the same.
constexpr int preMachinesTrackCount = ChannelMixer::firstMachineTrack();
/// @brief ... and of one from before the 99€ page's outputs, after those: the same.
constexpr int preRackTrackCount = ChannelMixer::rackTrack(0);
/// @brief ... and of one from before MACHINA's, after those: the same, and the rack's own slot came one earlier.
constexpr int preMachinaTrackCount = ChannelMixer::trackCount - ChannelMixer::avrTracks - ChannelMixer::manglerTracks - ChannelMixer::vcs3Tracks - ChannelMixer::lamaTracks - ChannelMixer::lateMachineTracks;
/// @brief ... and of one from before the Acid Lamas', after those: only the effect slots past the tracks moved.
constexpr int preLamaTrackCount = ChannelMixer::trackCount - ChannelMixer::avrTracks - ChannelMixer::manglerTracks - ChannelMixer::vcs3Tracks - ChannelMixer::lamaTracks;
/// @brief ... and of one from before the VCS3s', after those: the same.
constexpr int preVcs3TrackCount = ChannelMixer::trackCount - ChannelMixer::avrTracks - ChannelMixer::manglerTracks - ChannelMixer::vcs3Tracks;
/// @brief ... and of one from before the MANGLERs', after those: the same.
constexpr int preManglerTrackCount = ChannelMixer::trackCount - ChannelMixer::avrTracks - ChannelMixer::manglerTracks;
/// @brief ... and of one from before the AVRs', the very last: the same.
constexpr int preAvrTrackCount = ChannelMixer::trackCount - ChannelMixer::avrTracks;
/// @brief A file without a "mixer" record is from before the twonk mixer's tracks, the last
///        ones. The numbers that count past the tracks (the effect slots) were lower by them.
///        One that counts as many less as the PIF and the Laika is from before those, which went
///        in ahead of the mixer's.
/// Every one of those is from before the groups too, the very last tracks, and before the SLICER.
constexpr int oldTrackCount(bool pooled, bool mixerCounted)
{
    return preSynthsTrackCount - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::groupTracks - ChannelMixer::pifTracks - ChannelMixer::slicerTracks -
           (mixerCounted ? 0 : ChannelMixer::mxrTracks) - (pooled ? poolGrowth : 0);
}
/// @brief The tracks of a file from after the PIF and the Laika, before the groups (and the SLICER).
constexpr int preGroupTrackCount = preSynthsTrackCount - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::groupTracks - ChannelMixer::slicerTracks;
/// @brief The tracks of a file from after the groups, before the SLICER (which went in after the
///        Laika, ahead of the mixer's channels).
constexpr int preSlicerTrackCount = preSynthsTrackCount - ChannelMixer::polyTracks - ChannelMixer::gameTracks - ChannelMixer::slicerTracks;
/// @brief The tracks of a file from before the GAME, a track after all of those: none moved for it, but the
///        effect slots past the tracks (the buses', the strips') counted one track less.
constexpr int preGameTrackCount = preSynthsTrackCount - ChannelMixer::polyTracks - ChannelMixer::gameTracks;

/// @brief ... and of one from before the POLY page's synth, the last track now: the same.
constexpr int prePolyTrackCount = preSynthsTrackCount - ChannelMixer::polyTracks;

/// @brief Mixer track @p track of the old numbering, in the new one. @p pooled: of the 48-track
///        pool; @p pifMissing: from before the PIF and the Laika (which went in ahead of the
///        mixer's channels); @p slicerMissing: from before the SLICER (after the Laika, ahead of
///        the mixer's channels too). The groups came last: no track moved for them.
constexpr int grownTrack(int track, bool pooled, bool pifMissing = true, bool slicerMissing = true)
{
    int grown = !pooled || track < oldPool ? track : track + poolGrowth;
    if (pifMissing && grown >= ChannelMixer::pifTrack()) grown += ChannelMixer::pifTracks;
    if (slicerMissing && grown >= ChannelMixer::slicerTrack()) grown += ChannelMixer::slicerTracks;
    return grown;
}

/// @brief Effect slot @p slot of the old numbering (inserts of every track, the buses, the
///        master and the input; then the strips; then the drones), in the new one.
int grownSlot(int slot, bool pooled, int oldMixerTracks, bool pifMissing, bool slicerMissing)
{
    constexpr int ic = ChannelMixer::insertCount, buses = ChannelMixer::busCount;
    const int oldStripBase = (oldMixerTracks + buses + 2) * ic;
    const int oldSlotCount = oldStripBase + (buses + 1 + oldMixerTracks) * 2;
    if (slot < 0)
        return slot;
    if (slot >= oldSlotCount) {   // a drone's, a POLY synth's, a drum machine's, the 99€ rack's: that one is after the machines (CellRack::rack99), now one more
        const int moved = slot - oldSlotCount + ChannelMixer::slotCount;
        return oldMixerTracks < preLamaTrackCount && moved >= ChannelMixer::slotCount + 1 + synths::each + drm::machina ? moved + 1 : moved;
    }
    if (slot >= oldStripBase) {   // a strip: the buses', the master's, then each track's
        int owner = (slot - oldStripBase) / 2;
        const int stage = (slot - oldStripBase) % 2;
        if (owner >= buses + 1)
            owner = buses + 1 + grownTrack(owner - buses - 1, pooled, pifMissing, slicerMissing);
        return ChannelMixer::stripSlot(owner, stage);
    }
    if (slot < oldMixerTracks * ic)   // a track's insert
        return grownTrack(slot / ic, pooled, pifMissing, slicerMissing) * ic + slot % ic;
    return slot - oldMixerTracks * ic + ChannelMixer::trackCount * ic;   // a bus's, the master's, the input's
}

}  // namespace

Session::Session(Sequencer& sequencer, Parameters& params, SamplePacks& packs, VideoControl& video,
                 SynthPlayer& synth, SynthPatches& patches)
    : sequencer(sequencer)
    , params(params)
    , packs(packs)
    , video(video)
    , synth(synth)
    , patches(patches)
{
}

std::string Session::captureCore() const
{
    std::string out = "page " + std::to_string(sequencer.page()) + "\n";
    out += "pool " + std::to_string(Sequencer::poolSize) + "\n";   // the mixer's track and slot numbers are this pool's
    out += "mixer " + std::to_string(ChannelMixer::trackCount) + "\n";   // ... and this many mixer tracks'
    out += proOneBoardLine;   // the Pro-Ones' knobs are the board's
    // the tracks in use, in their order; nothing else is written about the others
    for (int k = 0; k < Sequencer::kindCount; ++k) {
        out += std::string("lanes ") + laneNames[k];
        for (int track : sequencer.lane(static_cast<Sequencer::Kind>(k)))
            out += " " + std::to_string(track);
        out += "\n";
    }
    if (tb303)
        out += tb303->capture(params);   // the 303s' patterns, the edited ones included
    if (const Parameter* here = params.find("mc202.1.here"); mc202 && (!here || here->boolValue()))
        out += mc202->capture();   // the MC-202's two channels of notes, while it is there
    out += KeyArp::capture();   // the keyboards' arpeggiators
    out += PolySeq::capture();   // the POLY and the CHIP page's sequencers
    out += "order";   // the x0x screen's order across the kinds
    for (int track : sequencer.order())
        out += " " + std::to_string(track);
    out += "\n";
    if (drumTabs) {
        drumTabs->prune(sequencer);
        out += drumTabs->capture();   // the DRUMS screen's kit tabs
    }
    if (xyPad)   // the X/Y pad's take
        out += xyPad->capture();
    if (groupNames)   // the mixer groups' names
        for (int g = 0; g < ChannelMixer::groupTracks; ++g)
            if (!groupNames[g].empty()) out += "groupname " + std::to_string(g + 1) + " " + groupNames[g] + "\n";
    char number[32];
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& param = params.at(i);
        if (param.retired())
            continue;  // its owner is gone
        if (param.id().rfind("video.", 0) == 0)
            continue;  // indexes into the C2's catalog; the routing lines carry this by name
        if (param.id().rfind("seq1601.", 0) == 0)
            continue;  // a sequencer's outputs: what it plays now, not a setting
        if (XyPad::isPointParam(param.id()))
            continue;  // the X/Y pad's points: where they are now, written by the pad
        const int owner = trackOfId(param.id());
        if (owner >= 0 && !sequencer.isActive(owner))
            continue;
        if (param.role() == ParamRole::trackMachine) {
            const int m = packs.clampMachine(param.intValue());
            if (m >= 0)
                out += "machine " + std::to_string(param.index()) + " " + packs.machines()[static_cast<std::size_t>(m)].name + "\n";
            continue;
        }
        if (param.role() == ParamRole::trackSound) {
            const Parameter* machine = params.find(trackId(param.index(), ".sample.machine"));
            const int m = machine ? packs.clampMachine(machine->intValue()) : -1;
            const int s = m >= 0 ? packs.clampSound(m, param.intValue()) : -1;
            if (s >= 0)
                out += "sound " + std::to_string(param.index()) + " " +
                       packs.machines()[static_cast<std::size_t>(m)].sounds[static_cast<std::size_t>(s)].name + "\n";
            continue;
        }
        const float value = standing ? standing(param.id()).value_or(param.value()) : param.value();   // a note may hold it elsewhere just now
        std::snprintf(number, sizeof number, " %g\n", static_cast<double>(value));
        out += "param " + param.id() + number;
    }

    const std::vector<Track>& tracks = sequencer.tracks();
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        if (!sequencer.isActive(static_cast<int>(t)))
            continue;
        for (int s = 0; s < Track::maxSteps; ++s) {
            const Track::Step& step = tracks[t].stepAt(s);
            if (!step.on && !step.tweaked())
                continue;
            out += "step " + std::to_string(t) + " " + std::to_string(s);
            if (step.on)
                out += " on";
            if (step.level != 1.0f)
                appendField(out, "level", step.level);
            if (step.pitch != 0)
                appendField(out, "pitch", static_cast<float>(step.pitch));
            if (step.cutoff != 0.0f)
                appendField(out, "cut", step.cutoff);
            if (step.reso != 0.0f)
                appendField(out, "reso", step.reso);
            if (step.decay != 0.0f)
                appendField(out, "decay", step.decay);
            if (step.ratchet != 1)
                appendField(out, "ratchet", static_cast<float>(step.ratchet));
            if (step.inputMod != 0)
                appendField(out, "inmod", static_cast<float>(step.inputMod));
            if (step.inputModDepth != 1.0f)
                appendField(out, "indepth", step.inputModDepth);
            if (step.nudge != 0.0f)
                appendField(out, "nudge", step.nudge);
            out += '\n';
        }
        const std::vector<plock::Lane>& locks = tracks[t].locks();
        for (std::size_t l = 0; l < locks.size(); ++l) {   // a lane, then its steps
            out += "lock " + std::to_string(t) + " " + locks[l].param;
            appendField(out, "last", locks[l].last);
            out += '\n';
            for (int s = 0; s < plock::steps; ++s) {
                const plock::Step& step = locks[l].step[static_cast<std::size_t>(s)];
                if (!step.on && step.value < 0.0f && step.ratchet == 1)
                    continue;
                out += "lockstep " + std::to_string(t) + " " + std::to_string(l) + " " + std::to_string(s);
                if (step.on)
                    out += " on";
                if (step.value >= 0.0f)
                    appendField(out, "value", step.value);
                if (step.ratchet != 1)
                    appendField(out, "ratchet", static_cast<float>(step.ratchet));
                out += '\n';
            }
        }
    }
    out += captureSynth();
    if (mods)
        out += mods->capture();   // the MOD screen's routes
    return out;
}

namespace {
/// @brief A note of the roll as records: "note" or "glide" when it lies on whole steps, as before it could do otherwise; else
///        "notex" with its place in fine parts. What it holds and the sound it starts follow, a line each.
void appendNote(std::string& out, int voice, const SynthPattern::Note& n)
{
    const std::string v = std::to_string(voice) + " ";
    const auto num = [](float x) { return formatValue(x); };
    const bool whole = n.at % SynthPattern::fine == 0 && n.span % SynthPattern::fine == 0;
    if (whole && !n.glides()) {
        out += "note " + v + std::to_string(n.start()) + " " + std::to_string(n.pitch) + " " + std::to_string(n.length()) + " " + std::to_string(n.velocity) + "\n";
    } else if (whole && n.length() == static_cast<int>(n.glide.size())) {
        // A drawn note carries its line, one pitch per step, written as given so a
        // line drawn between the semitones comes back between them.
        out += "glide " + v + std::to_string(n.start()) + " " + std::to_string(n.velocity);
        for (float semitone : n.glide) out += " " + num(semitone);
        out += "\n";
    } else {
        out += "notex " + v + std::to_string(n.at) + " " + std::to_string(n.span) + " " + std::to_string(n.pitch) + " " + std::to_string(n.velocity);
        for (float semitone : n.glide) out += " " + num(semitone);
        out += "\n";
    }
    for (const SynthPattern::Event& e : n.events) out += "noteevent " + v + num(e.value) + " " + e.target + "\n";
    if (const SynthPattern::Sound& s = n.sound; s.on())
        out += "notesound " + v + std::to_string(s.source) + " " + std::to_string(s.rack) + " " + std::to_string(s.index) + " " + std::to_string(s.mode) + " " +
               std::to_string((s.sync ? 1 : 0) + (s.around ? 2 : 0) + (s.keys ? 4 : 0) + (s.alone ? 8 : 0)) + " " + num(s.attack) + " " + num(s.decay) + " " + num(s.sustain) + " " +
               num(s.release) + " " + num(s.level) + " " + num(s.start) + " " + std::to_string(s.tune) + " " + (s.bank.empty() ? "-" : s.bank) + " " + s.name + "\n";
}
}  // namespace

/// @brief The synth voices: their rolls, and the patches the Core holds for the board.
///
/// Only values that differ from the board's defaults are written, so a file stays small and
/// a parameter added later takes its default rather than whatever happened to be in an old
/// file at that position.
std::string Session::captureSynth() const
{
    std::string out;
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
        const SynthPattern& roll = synth.pattern(v);
        out += "roll " + std::to_string(v) + " " + std::to_string(roll.length()) + " " +
               std::to_string(roll.division()) + " " + std::to_string(synth.muted(v) ? 1 : 0) + "\n";
        for (const SynthPattern::Note& n : roll.notes()) appendNote(out, v, n);
    }
    // the board's patches are not written: they are the CTRLR page's ODDY instances' parameters now
    if (noteSources) out += noteSources->capture();
    if (ton4ble) out += ton4ble->capture();
    if (arrange) out += arrange->capture();
    return out;
}

std::string Session::captureVideo()
{
    std::istringstream routing(video.routingText());
    std::string out, line;
    while (std::getline(routing, line))
        out += "v " + line + "\n";
    return out;
}

std::string Session::capture()
{
    return captureCore() + captureVideo();
}

std::string Session::settled(std::string core) const
{
    if (!xyPad || !mods || !xyPad->moving()) return core;
    for (const ModMatrix::Route& r : mods->routes()) {
        if (r.source.rfind("param:", 0) != 0 || r.destination.rfind("param:", 0) != 0 || !XyPad::isPointParam(r.source.substr(6))) continue;
        const std::size_t at = core.find("\nparam " + r.destination.substr(6) + " ");
        if (at != std::string::npos) core.erase(at, core.find('\n', at + 1) - at);
    }
    return core;
}

bool Session::captureIfChanged(std::string& body)
{
    std::string core = captureCore();
    std::string now = settled(core);
    if (now == lastCore && video.edits() == lastVideoEdits)
        return false;
    lastCore = std::move(now);
    lastVideoEdits = video.edits();
    body = core + captureVideo();
    return true;
}

void Session::mark()
{
    lastCore = settled(captureCore());
    lastVideoEdits = video.edits();
}

void Session::applyEmpty()
{
    // A file only says what it changes, so a loaded session leaves untouched whatever it
    // does not mention - including the sound of a track it does not use, which a track
    // added later would inherit. Clean means every parameter back where it started.
    // The tempo is a setting of the room, not of the song, so it stays.
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        if (param.id() == "transport.tempo" || param.id().rfind("ctrlr.", 0) == 0)
            continue;   // the room's tempo, and the outboard gear's settings: kept unless the file says
        setIfChanged(param, param.defaultValue());
    }
    // a sound is counted against its machine, which has just changed under it
    for (int t = 0; t < static_cast<int>(sequencer.tracks().size()); ++t) {
        Parameter* machine = params.find(trackId(t, ".sample.machine"));
        Parameter* sound = params.find(trackId(t, ".sample.sound"));
        if (!machine || !sound)
            continue;
        const int m = packs.clampMachine(machine->intValue());
        if (m < 0)
            continue;
        sound->setRange(0.0f, static_cast<float>(std::max(0, packs.soundCount(m) - 1)));
        setIfChanged(*sound, sound->defaultValue());
    }
    // the rest is an ordinary load of a file with both lanes empty: it clears the steps,
    // the synth patches and rolls and the 1601, then marks the result as saved
    // and no NOTES tabs ("source none": taken off, all of them)
    apply("lanes sampler\nlanes drumsynth\nlanes midi\nsource none 0\n");
    emptyProject(params);
}

void Session::emptyProject(Parameters& params)
{
    for (int v = 1; Parameter* power = params.find("tb303." + std::to_string(v) + ".power"); ++v) power->set(0.0f);
}

void Session::apply(const std::string& body)
{
    params.clearStash();   // values for parameters that are not there: this session's only
    // the old six-way DIVs read, and the new divisions a session already has
    struct LegacyDiv { int voice; odyssey::Param id; std::uint16_t value; };
    struct NewDiv { int voice; odyssey::Param id; };
    std::vector<LegacyDiv> legacyDivs;
    std::array<std::vector<SynthPattern::Note>, SynthPlayer::voiceCount> rolls;   // read whole, then put in
    std::vector<NewDiv> newDivs;
    std::vector<Track>& tracks = sequencer.tracks();
    for (Track& track : tracks) {
        for (int s = 0; s < Track::maxSteps; ++s)
            track.stepAt(s) = Track::Step{};
        track.locks().clear();
    }

    // the synth rolls and patches start clean too, so a file never inherits what
    // happened to be loaded before it
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
        synth.pattern(v).clear();
        synth.setMuted(v, false);
    }
    patches.reset();
    patchLines = 0;
    if (arrange) arrange->apply(body);
    if (ton4ble) ton4ble->apply(body);   // first: what its curves hold is let go before the session's values come
    if (noteSources) noteSources->apply(body);   // which there are, and what they hold: their parameters come with the rest
    if (mods)
        mods->clear();    // nor the routes
    KeyArp::resetAll();   // nor the keyboards' arpeggiators
    PolySeq::resetAll();

    const int trackCount = static_cast<int>(tracks.size());
    // the lanes first, so the rest lands on tracks in use; a file from before tracks could be
    // added or removed has none and gets the start layout, which its track numbers match
    {
        bool found = false;
        std::vector<int> order;
        std::istringstream scan(body);
        std::string line;
        sequencer.setLane(Sequencer::Kind::midi, {});   // a file from before MIDI tracks has none
        sequencer.setLane(Sequencer::Kind::machine, {});   // nor drum machines
        while (std::getline(scan, line)) {
            if (line.rfind("order", 0) == 0) {
                std::istringstream fields(line.substr(5));
                int track = 0;
                while (fields >> track)
                    order.push_back(track);
                continue;
            }
            if (line.rfind("lanes ", 0) != 0)
                continue;
            std::istringstream fields(line.substr(6));
            std::string name;
            fields >> name;
            std::vector<int> lane;
            int track = 0;
            while (fields >> track)
                lane.push_back(track);
            if (name == laneNames[0])
                sequencer.setLane(Sequencer::Kind::sampler, lane);
            else if (name == laneNames[1])
                sequencer.setLane(Sequencer::Kind::drumSynth, lane);
            else if (name == laneNames[2])
                sequencer.setLane(Sequencer::Kind::midi, lane);
            else if (name == laneNames[3])
                sequencer.setLane(Sequencer::Kind::machine, lane);
            found = true;
        }
        if (!found)
            sequencer.resetLanes();
        sequencer.setOrder(order);   // none (an older file): each kind in turn, as the lanes
    }
    std::string videoText;
    std::istringstream in(body);
    std::string line;
    int pool = oldPool;        // the pool the file's mixer numbers count in
    int mixerTracks = 0;       // how many it counted
    bool mixerCounted = false; // written since the twonk mixer's tracks
    if (drumTabs)
        drumTabs->clear();     // a file never inherits the tabs loaded before it
    if (groupNames)
        for (int g = 0; g < ChannelMixer::groupTracks; ++g) groupNames[g].clear();   // nor the groups' names
    if (xyPad)
        xyPad->clear();   // nor the pad's take
    if (tb303)
        tb303->clear();   // a file never inherits the patterns loaded before it
    bool mc202Seen = false;
    if (mc202) mc202->factory();   // nor the MC-202's sequence
    while (std::getline(in, line)) {
        if (line.rfind("drivemodels ", 0) == 0)
            continue;   // from when the DRIVE inserts' values were the core's
        if (line.rfind("proone ", 0) == 0)
            continue;   // see convertProOnes
        if (line.rfind("pool ", 0) == 0) {
            pool = std::atoi(line.c_str() + 5);
            continue;
        }
        if (line.rfind("mixer ", 0) == 0) {
            mixerCounted = true;
            mixerTracks = std::atoi(line.c_str() + 6);
            continue;
        }
        if (line.rfind("groupname ", 0) == 0) {
            const std::size_t space = line.find(' ', 10);
            const int g = std::atoi(line.c_str() + 10) - 1;
            if (groupNames && g >= 0 && g < ChannelMixer::groupTracks && space != std::string::npos)
                groupNames[g] = line.substr(space + 1);
            continue;
        }
        if (xyPad && xyPad->apply(line))
            continue;
        if (line.rfind("drumtab ", 0) == 0) {
            if (drumTabs)
                drumTabs->applyRecord(line.substr(8));
            continue;
        }
        if (tb303 && tb303->apply(line))
            continue;
        if (mc202 && line.rfind("mc202 ", 0) == 0) {
            mc202Seen = true;
            mc202->apply(line);
            continue;
        }
        if (line.rfind("v ", 0) == 0) {
            videoText += line.substr(2) + "\n";
            continue;
        }
        std::istringstream fields(line);
        std::string kind;
        fields >> kind;
        if (kind == "mod") {
            if (mods) {
                std::string rest;
                std::getline(fields, rest);
                mods->applyRecord(rest);
            }
        } else if (kind == "roll") {
            int v = -1, length = 16, division = SynthPattern::defaultDivision, mute = 0;
            if (!(fields >> v >> length >> division) || v < 0 || v >= SynthPlayer::voiceCount)
                continue;
            fields >> mute;                 // absent in a file written before muting existed
            synth.pattern(v).setLength(length);
            synth.pattern(v).setDivision(division);
            synth.setMuted(v, mute != 0);
        } else if (kind == "note") {
            int v = -1, step = 0, pitch = 60, length = 1, velocity = 100;
            if (!(fields >> v >> step >> pitch >> length >> velocity) ||
                v < 0 || v >= SynthPlayer::voiceCount)
                continue;
            if (step < 0 || pitch < SynthPattern::lowestPitch || pitch > SynthPattern::highestPitch) continue;
            SynthPattern::Note n;
            n.at = step * SynthPattern::fine, n.span = std::max(1, length) * SynthPattern::fine;
            n.pitch = pitch, n.velocity = velocity;
            rolls[static_cast<std::size_t>(v)].push_back(std::move(n));
        } else if (kind == "notex") {
            int v = -1;
            SynthPattern::Note n;
            if (!(fields >> v >> n.at >> n.span >> n.pitch >> n.velocity) || v < 0 || v >= SynthPlayer::voiceCount || n.at < 0)
                continue;
            float semitone = 0.0f;
            while (fields >> semitone) n.glide.push_back(semitone);
            rolls[static_cast<std::size_t>(v)].push_back(std::move(n));
        } else if (kind == "noteevent") {   // of the note before it
            int v = -1;
            float value = 0.0f;
            std::string target;
            if (!(fields >> v >> value >> target) || v < 0 || v >= SynthPlayer::voiceCount || rolls[static_cast<std::size_t>(v)].empty())
                continue;
            rolls[static_cast<std::size_t>(v)].back().setEvent(target, value);
        } else if (kind == "notesound") {
            int v = -1, flags = 0;
            SynthPattern::Sound s;
            if (!(fields >> v >> s.source >> s.rack >> s.index >> s.mode >> flags >> s.attack >> s.decay >> s.sustain >> s.release >> s.level >> s.start >> s.tune >> s.bank) ||
                v < 0 || v >= SynthPlayer::voiceCount || rolls[static_cast<std::size_t>(v)].empty())
                continue;
            s.source = std::clamp(s.source, 0, 2), s.rack = std::clamp(s.rack, 0, 7), s.mode = std::clamp(s.mode, 0, SynthPattern::Sound::modes - 1);
            s.sync = (flags & 1) != 0, s.around = (flags & 2) != 0, s.keys = (flags & 4) != 0, s.alone = (flags & 8) != 0;
            if (s.bank == "-") s.bank.clear();
            std::getline(fields >> std::ws, s.name);
            rolls[static_cast<std::size_t>(v)].back().sound = std::move(s);
        } else if (kind == "glide") {
            int v = -1, step = 0, velocity = 100;
            if (!(fields >> v >> step >> velocity) || v < 0 || v >= SynthPlayer::voiceCount)
                continue;
            std::vector<float> line;
            float semitone = 0.0f;
            while (fields >> semitone) line.push_back(semitone);
            if (line.empty() || step < 0) continue;
            SynthPattern::Note n;
            n.at = step * SynthPattern::fine, n.span = static_cast<int>(line.size()) * SynthPattern::fine;
            n.velocity = velocity, n.glide = std::move(line);
            rolls[static_cast<std::size_t>(v)].push_back(std::move(n));
        } else if (kind == "patch") {
            std::string who;
            unsigned id = 0;
            unsigned value = 0;
            if (!(fields >> who >> id >> value)) continue;
            if (value > 65535) continue;
            const auto param = static_cast<odyssey::Param>(id);
            if (odyssey::paramInfo(param) == nullptr) continue;   // unknown to this build
            if (who != "g") {   // an old session's DIV: kept, and carried onto the new table below
                const int v = std::atoi(who.c_str());
                if (v >= 0 && v < SynthPatches::voiceCount) {
                    if (param == odyssey::Param::lfoDiv || param == odyssey::Param::shDiv || param == odyssey::Param::retrigDiv)
                        legacyDivs.push_back({v, param, static_cast<std::uint16_t>(value)});
                    if (param == odyssey::Param::lfoDivision || param == odyssey::Param::shDivision || param == odyssey::Param::retrigDivision)
                        newDivs.push_back({v, param});
                }
            }
            ++patchLines;
            if (who == "g") {
                patches.set(0, param, static_cast<std::uint16_t>(value));
            } else {
                const int v = std::atoi(who.c_str());
                if (v < 0 || v >= SynthPatches::voiceCount) continue;
                patches.set(v, param, static_cast<std::uint16_t>(value));
            }
        } else if (kind == "page") {
            int page = 0;
            if (fields >> page)
                sequencer.setPage(page);
        } else if (kind == "param") {
            std::string id;
            float value = 0.0f;
            if (fields >> id >> value) {
                if (Parameter* param = params.find(id)) {
                    setIfChanged(*param, value);
                    if (param->role() == ParamRole::chipType) {
                        // the slot's knobs come next: not held back by the range of the chip that was in it. The type, set
                        // again, gives them this one's
                        const std::string slot = id.substr(0, id.size() - 4);
                        for (int k = 0; Parameter* knob = params.find(slot + "p" + std::to_string(k)); ++k) knob->setRange(-128.0f, 4095.0f);
                        param->set(value);
                    }
                }
                else
                    params.stash(id, value);   // a cell's, say: its slot gets the cell once its type is set
            }
        } else if (kind == "machine") {
            int t = -1;
            std::string name;
            if (!(fields >> t >> name) || t < 0 || t >= trackCount)
                continue;
            const int index = packs.findMachine(name);
            Parameter* machine = params.find(trackId(t, ".sample.machine"));
            Parameter* sound = params.find(trackId(t, ".sample.sound"));
            if (index < 0 || !machine || !sound) {
                std::fprintf(stderr, "session: machine %s is not installed\n", name.c_str());
                continue;
            }
            setIfChanged(*machine, static_cast<float>(index));
            // the sound line follows, and must not be clamped to the previous machine's sound count
            sound->setRange(0.0f, static_cast<float>(std::max(0, packs.soundCount(index) - 1)));
        } else if (kind == "sound") {
            int t = -1;
            std::string name;
            if (!(fields >> t >> name) || t < 0 || t >= trackCount)
                continue;
            Parameter* machine = params.find(trackId(t, ".sample.machine"));
            Parameter* sound = params.find(trackId(t, ".sample.sound"));
            const int m = machine ? packs.clampMachine(machine->intValue()) : -1;
            if (m < 0 || !sound)
                continue;
            const int index = packs.findSound(m, name);
            if (index >= 0)
                setIfChanged(*sound, static_cast<float>(index));
        } else if (kind == "arp") {
            std::string record;
            std::getline(fields >> std::ws, record);
            KeyArp::restore(record);
        } else if (kind == "polyseq") {
            std::string record;
            std::getline(fields >> std::ws, record);
            PolySeq::restore(record);
        } else if (kind == "chipseq") {
            std::string record;
            std::getline(fields >> std::ws, record);
            PolySeq::restore(record, true);
        } else if (kind == "step") {
            int t = -1;
            int s = -1;
            if (!(fields >> t >> s) || t < 0 || t >= trackCount || s < 0 || s >= Track::maxSteps)
                continue;
            Track& track = tracks[static_cast<std::size_t>(t)];
            Track::Step& step = track.stepAt(s);
            std::string field;
            while (fields >> field) {
                if (field == "on") {
                    step.on = true;
                    continue;
                }
                const std::size_t equals = field.find('=');
                if (equals == std::string::npos)
                    continue;
                const std::string key = field.substr(0, equals);
                const float value = static_cast<float>(std::atof(field.c_str() + equals + 1));
                if (key == "level") step.level = value;
                else if (key == "pitch") step.pitch = static_cast<int>(value);
                else if (key == "cut") step.cutoff = value;
                else if (key == "reso") step.reso = value;
                else if (key == "decay") step.decay = value;
                else if (key == "ratchet") step.ratchet = static_cast<int>(value);
                else if (key == "inmod") step.inputMod = static_cast<int>(value);
                else if (key == "indepth") step.inputModDepth = value;
                else if (key == "nudge") step.nudge = value;
            }
            track.clampStep(s);
        } else if (kind == "lock") {
            int t = -1;
            plock::Lane lane;
            std::string field;
            if (!(fields >> t >> lane.param) || t < 0 || t >= trackCount)
                continue;
            if (fields >> field && field.rfind("last=", 0) == 0)
                lane.last = std::clamp(static_cast<float>(std::atof(field.c_str() + 5)), 0.0f, 1.0f);
            tracks[static_cast<std::size_t>(t)].locks().push_back(std::move(lane));
        } else if (kind == "lockstep") {
            int t = -1, l = -1, s = -1;
            if (!(fields >> t >> l >> s) || t < 0 || t >= trackCount || s < 0 || s >= plock::steps)
                continue;
            std::vector<plock::Lane>& locks = tracks[static_cast<std::size_t>(t)].locks();
            if (l < 0 || l >= static_cast<int>(locks.size()))
                continue;
            plock::Step& step = locks[static_cast<std::size_t>(l)].step[static_cast<std::size_t>(s)];
            std::string field;
            while (fields >> field) {
                if (field == "on") step.on = true;
                else if (field.rfind("value=", 0) == 0) step.value = std::clamp(static_cast<float>(std::atof(field.c_str() + 6)), 0.0f, 1.0f);
                else if (field.rfind("ratchet=", 0) == 0) step.ratchet = std::clamp(std::atoi(field.c_str() + 8), 1, Track::maxRatchet);
            }
            if (step.on && step.value < 0.0f) step.value = locks[static_cast<std::size_t>(l)].last;
        }
    }
    // An old session's six-way DIV, where the file has no division on the new table: carried
    // across to the note value its timing was (the board reads the old one the same way).
    for (const LegacyDiv& old : legacyDivs) {
        const odyssey::Param target = old.id == odyssey::Param::lfoDiv ? odyssey::Param::lfoDivision
                                      : old.id == odyssey::Param::shDiv ? odyssey::Param::shDivision
                                                                        : odyssey::Param::retrigDivision;
        const bool has = std::any_of(newDivs.begin(), newDivs.end(), [&](const NewDiv& d) { return d.voice == old.voice && d.id == target; });
        const odyssey::ParamInfo* from = odyssey::paramInfo(old.id);
        const odyssey::ParamInfo* to = odyssey::paramInfo(target);
        if (has || !from || !to)
            continue;
        const int six = odyssey::choiceOf(old.value, 6);
        const int index = old.id == odyssey::Param::lfoDiv ? odyssey::legacyLfoDivision(six) : odyssey::legacyDivision(six);
        patches.set(old.voice, target, odyssey::paramFromValue(*to, static_cast<float>(index)));
    }
    if (Parameter* here = params.find("mc202.1.here"); here && mc202Seen && !here->boolValue()) {
        // from when the MC-202 was always there: it still is if anything was done with it, switched on or not
        bool used = mc202->capture() != Mc202().capture();
        for (int i = 0; i < params.count() && !used; ++i) {
            const Parameter& p = params.at(i);
            used = p.id().rfind("mc202.1.", 0) == 0 && !p.retired() && p.value() != p.defaultValue();
        }
        if (used) here->set(1.0f);
    }
    for (int v = 0; v < SynthPlayer::voiceCount; ++v)
        if (!rolls[static_cast<std::size_t>(v)].empty()) synth.pattern(v).replace(std::move(rolls[static_cast<std::size_t>(v)]));
    if (pool == oldPool || !mixerCounted || mixerTracks == oldTrackCount(false, true))
        growMixer(pool == oldPool, oldTrackCount(pool == oldPool, mixerCounted), true, true);
    else if (mixerTracks == preGroupTrackCount || mixerTracks == preSlicerTrackCount)   // from before the groups or the SLICER
        growMixer(false, mixerTracks, false, true);
    else if (mixerTracks == preGameTrackCount || mixerTracks == prePolyTrackCount || mixerTracks == preSynthsTrackCount ||
             mixerTracks == preMachinesTrackCount || mixerTracks == preRackTrackCount || mixerTracks == preMachinaTrackCount || mixerTracks == preLamaTrackCount || mixerTracks == preVcs3TrackCount || mixerTracks == preManglerTrackCount || mixerTracks == preAvrTrackCount)   // from before the GAME, the POLY page, the further synths, the drum machines, the 99€ page, MACHINA, the Acid Lamas, the VCS3s, the MANGLERs or the AVRs
        growMixer(false, mixerTracks, false, false);
    if (drumTabs)
        drumTabs->prune(sequencer);
    if (!videoText.empty())
        video.setRoutingText(videoText);
    mark();
}

void Session::growMixer(bool pooled, int oldMixerTracks, bool pifMissing, bool slicerMissing)
{
    // the mod routes' effect slots
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::string& id = param.id();
        if (id.rfind("mod.route.", 0) == 0 && id.size() > 5 && id.compare(id.size() - 5, 5, ".slot") == 0 && param.intValue() >= 0)
            setIfChanged(param, static_cast<float>(grownSlot(param.intValue(), pooled, oldMixerTracks, pifMissing, slicerMissing)));
    }
}
