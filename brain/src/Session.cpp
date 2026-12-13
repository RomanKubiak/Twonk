#include "Session.hpp"

#include "ChannelMixer.hpp"
#include "DrumTabs.hpp"

#include "Mc202.hpp"
#include "Tb303Bank.hpp"
#include "XyPad.hpp"
#include "Effects.hpp"

#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "ModMatrix.hpp"
#include "Seq1601.hpp"
#include "Sequencer.hpp"
#include "SynthPatches.hpp"
#include "SynthPlayer.hpp"
#include "VideoControl.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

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

constexpr const char* laneNames[Sequencer::kindCount] = {"sampler", "drumsynth", "midi"};

/// @brief A file without a "pool" record is from the 48-track pool (before the sampler tracks
///        after the MIDI ones). Every mixer track past the pool sat that much lower then.
constexpr int oldPool = 48;
constexpr int poolGrowth = Sequencer::poolSize - oldPool;
/// @brief A file without a "mixer" record is from before the twonk mixer's tracks, the last
///        ones. The numbers that count past the tracks (the effect slots) were lower by them.
///        One that counts as many less as the PIF and the Laika is from before those, which went
///        in ahead of the mixer's.
/// Every one of those is from before the groups too, the very last tracks.
constexpr int oldTrackCount(bool pooled, bool mixerCounted)
{
    return ChannelMixer::trackCount - ChannelMixer::groupTracks - ChannelMixer::pifTracks - (mixerCounted ? 0 : ChannelMixer::mxrTracks) -
           (pooled ? poolGrowth : 0);
}
/// @brief The tracks of a file from after the PIF and the Laika, before the groups.
constexpr int preGroupTrackCount = ChannelMixer::trackCount - ChannelMixer::groupTracks;

/// @brief Mixer track @p track of the old numbering, in the new one. @p pooled: of the 48-track
///        pool; @p pifMissing: from before the PIF and the Laika (which went in ahead of the
///        mixer's channels). The groups came last: no track moved for them.
constexpr int grownTrack(int track, bool pooled, bool pifMissing = true)
{
    const int grown = !pooled || track < oldPool ? track : track + poolGrowth;
    return !pifMissing || grown < ChannelMixer::pifTrack() ? grown : grown + ChannelMixer::pifTracks;
}

/// @brief Effect slot @p slot of the old numbering (inserts of every track, the buses, the
///        master and the input; then the strips; then the drones), in the new one.
int grownSlot(int slot, bool pooled, int oldMixerTracks, bool pifMissing)
{
    constexpr int ic = ChannelMixer::insertCount, buses = ChannelMixer::busCount;
    const int oldStripBase = (oldMixerTracks + buses + 2) * ic;
    const int oldSlotCount = oldStripBase + (buses + 1 + oldMixerTracks) * 2;
    if (slot < 0)
        return slot;
    if (slot >= oldSlotCount)   // a drone's
        return slot - oldSlotCount + ChannelMixer::slotCount;
    if (slot >= oldStripBase) {   // a strip: the buses', the master's, then each track's
        int owner = (slot - oldStripBase) / 2;
        const int stage = (slot - oldStripBase) % 2;
        if (owner >= buses + 1)
            owner = buses + 1 + grownTrack(owner - buses - 1, pooled, pifMissing);
        return ChannelMixer::stripSlot(owner, stage);
    }
    if (slot < oldMixerTracks * ic)   // a track's insert
        return grownTrack(slot / ic, pooled, pifMissing) * ic + slot % ic;
    return slot - oldMixerTracks * ic + ChannelMixer::trackCount * ic;   // a bus's, the master's, the input's
}

}  // namespace

Session::Session(Sequencer& sequencer, Parameters& params, SamplePacks& packs, VideoControl& video,
                 SynthPlayer& synth, SynthPatches& patches, Seq1601& seq)
    : sequencer(sequencer)
    , params(params)
    , packs(packs)
    , video(video)
    , synth(synth)
    , patches(patches)
    , seq(seq)
{
}

std::string Session::captureCore() const
{
    std::string out = "page " + std::to_string(sequencer.page()) + "\n";
    out += "drivemodels 7\n";   // the DRIVE insert's MODEL values are on the seven-model scale (TBEND added)
    out += "pool " + std::to_string(Sequencer::poolSize) + "\n";   // the mixer's track and slot numbers are this pool's
    out += "mixer " + std::to_string(ChannelMixer::trackCount) + "\n";   // ... and this many mixer tracks'
    // the tracks in use, in their order; nothing else is written about the others
    for (int k = 0; k < Sequencer::kindCount; ++k) {
        out += std::string("lanes ") + laneNames[k];
        for (int track : sequencer.lane(static_cast<Sequencer::Kind>(k)))
            out += " " + std::to_string(track);
        out += "\n";
    }
    if (tb303)
        out += tb303->capture(params);   // the 303s' patterns, the edited ones included
    if (mc202)
        out += mc202->capture();   // the MC-202's two channels of notes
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
            continue;  // indexes into the Zero's catalog; the routing lines carry this by name
        if (param.id().rfind("seq1601.", 0) == 0)
            continue;  // a sequencer's outputs: what it plays now, not a setting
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
        std::snprintf(number, sizeof number, " %g\n", static_cast<double>(param.value()));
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
    }
    out += captureSynth();
    if (mods)
        out += mods->capture();   // the MOD screen's routes
    return out;
}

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
        for (const SynthPattern::Note& n : roll.notes()) {
            if (!n.glides()) {
                out += "note " + std::to_string(v) + " " + std::to_string(n.start) + " " +
                       std::to_string(n.pitch) + " " + std::to_string(n.length) + " " +
                       std::to_string(n.velocity) + "\n";
                continue;
            }
            // A drawn note carries its line, one pitch per step, written as given so a
            // line drawn between the semitones comes back between them.
            out += "glide " + std::to_string(v) + " " + std::to_string(n.start) + " " +
                   std::to_string(n.velocity);
            for (float semitone : n.glide) out += " " + formatValue(semitone);
            out += "\n";
        }
    }
    // the board's patches are not written: they are the CTRLR page's ODDY instances' parameters now
    out += captureSeq(seq, "seq");
    if (seq2)
        out += captureSeq(*seq2, "seq2");
    return out;
}

/// @brief The step sequencer: its settings, its two rows and its gate buses.
std::string Session::captureSeq(const Seq1601& seq, const std::string& prefix) const
{
    // the settings line keeps its old places (the three zeros were the voice link's), so an
    // older build still reads the rest
    std::string out = prefix + " " + std::to_string(seq.length()) + " " + std::to_string(seq.division()) + " 0 0 0 " +
                      std::to_string(static_cast<int>(seq.mode())) + " " + std::to_string(static_cast<int>(seq.order())) + " " +
                      std::to_string(static_cast<int>(seq.bus3())) + " " + std::to_string(seq.enabled() ? 1 : 0) + "\n";
    for (int r = 0; r < Seq1601::rows; ++r) {
        const Seq1601::Row& row = seq.row(r);
        out += prefix + "row " + std::to_string(r) + " 0 0 1";
        for (int s = 0; s < Seq1601::rowStages; ++s)
            out += " " + formatValue(row.cv[static_cast<std::size_t>(s)]);
        out += "\n";
        out += prefix + "out " + std::to_string(r) + " " + std::to_string(row.target) + " " + std::to_string(row.gateBus) + "\n";
    }
    for (int b = 0; b < Seq1601::gateBuses; ++b) {
        out += prefix + "gate " + std::to_string(b) + " ";
        for (int s = 0; s < Seq1601::allStages; ++s) out += seq.gate(b, s) ? '1' : '0';
        out += "\n";
    }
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

bool Session::captureIfChanged(std::string& body)
{
    std::string core = captureCore();
    if (core == lastCore && video.edits() == lastVideoEdits)
        return false;
    lastCore = std::move(core);
    lastVideoEdits = video.edits();
    body = lastCore + captureVideo();
    return true;
}

void Session::mark()
{
    lastCore = captureCore();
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
        if (param.id().rfind("transport.", 0) == 0 || param.id().rfind("ctrlr.", 0) == 0)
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
    apply("lanes sampler\nlanes drumsynth\nlanes midi\n");
}

void Session::apply(const std::string& body)
{
    params.clearStash();   // values for parameters that are not there: this session's only
    // the old six-way DIVs read, and the new divisions a session already has
    struct LegacyDiv { int voice; odyssey::Param id; std::uint16_t value; };
    struct NewDiv { int voice; odyssey::Param id; };
    std::vector<LegacyDiv> legacyDivs;
    std::vector<NewDiv> newDivs;
    std::vector<Track>& tracks = sequencer.tracks();
    for (Track& track : tracks)
        for (int s = 0; s < Track::maxSteps; ++s)
            track.stepAt(s) = Track::Step{};

    // the synth rolls and patches start clean too, so a file never inherits what
    // happened to be loaded before it
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) {
        synth.pattern(v).clear();
        synth.setMuted(v, false);
    }
    patches.reset();
    patchLines = 0;
    seq = Seq1601{};      // a file never inherits the sequencer that was loaded before it
    if (seq2) {
        *seq2 = Seq1601{};
    }
    if (mods)
        mods->clear();    // nor the routes

    const int trackCount = static_cast<int>(tracks.size());
    // the lanes first, so the rest lands on tracks in use; a file from before tracks could be
    // added or removed has none and gets the start layout, which its track numbers match
    {
        bool found = false;
        std::vector<int> order;
        std::istringstream scan(body);
        std::string line;
        sequencer.setLane(Sequencer::Kind::midi, {});   // a file from before MIDI tracks has none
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
            found = true;
        }
        if (!found)
            sequencer.resetLanes();
        sequencer.setOrder(order);   // none (an older file): each kind in turn, as the lanes
    }
    std::string videoText;
    std::istringstream in(body);
    std::string line;
    bool driveSeven = false;   // written after TBEND joined the DRIVE models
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
    bool mc202Seen = false;   // an older file, with no MC-202 in it, leaves its factory sequence
    while (std::getline(in, line)) {
        if (line.rfind("drivemodels ", 0) == 0) {
            driveSeven = std::atoi(line.c_str() + 12) >= 7;
            continue;
        }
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
            if (!mc202Seen) mc202->clearAll();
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
        } else if ((kind == "seq" || kind == "seq2") && (kind == "seq" || seq2)) {
            Seq1601& seq = kind == "seq" ? this->seq : *seq2;
            int len = 8, div = 2, unused = 0, mode = 0, order = 0, bus3 = 0, enabled = 1;
            if (!(fields >> len >> div >> unused >> unused >> unused)) continue;
            fields >> mode >> order >> bus3 >> enabled;   // absent in a file written before these existed
            seq.setMode(static_cast<Seq1601::Mode>(std::clamp(mode, 0, 1)));
            seq.setOrder(static_cast<Seq1601::Order>(std::clamp(order, 0, 1)));
            seq.setBus3(static_cast<Seq1601::Bus3>(std::clamp(bus3, 0, 2)));
            seq.setLength(len);                 // after the mode, which sets its ceiling
            seq.setDivision(div);
            seq.setEnabled(enabled != 0);
        } else if ((kind == "seqrow" || kind == "seq2row") && (kind == "seqrow" || seq2)) {
            Seq1601& seq = kind == "seqrow" ? this->seq : *seq2;
            int r = -1, dest = 0, param = 0;
            float amount = 1.0f;
            if (!(fields >> r >> dest >> param >> amount) || r < 0 || r >= Seq1601::rows)
                continue;
            Seq1601::Row& row = seq.row(r);
            // a file from before the outputs had engines: a row that played pitch plays the
            // first Odyssey voice; its seqout line, if any, follows and decides
            row.target = dest == 1 || dest == 3 || dest == 4 ? Seq1601::oddy1 : Seq1601::off;
            for (int s = 0; s < Seq1601::rowStages; ++s) {
                float cv = 0.5f;
                if (!(fields >> cv)) break;
                row.cv[static_cast<std::size_t>(s)] = std::clamp(cv, 0.0f, 1.0f);
            }
        } else if ((kind == "seqout" || kind == "seq2out") && (kind == "seqout" || seq2)) {
            Seq1601& seq = kind == "seqout" ? this->seq : *seq2;
            int r = -1, target = 0, bus = 0;
            if (!(fields >> r >> target >> bus) || r < 0 || r >= Seq1601::rows) continue;
            seq.row(r).target = std::clamp(target, 0, Seq1601::targetCount - 1);
            seq.row(r).gateBus = std::clamp(bus, 0, Seq1601::gateBuses - 1);
        } else if ((kind == "seqgate" || kind == "seq2gate") && (kind == "seqgate" || seq2)) {
            Seq1601& seq = kind == "seqgate" ? this->seq : *seq2;
            int b = -1;
            std::string bits;
            if (!(fields >> b >> bits) || b < 0 || b >= Seq1601::gateBuses) continue;
            for (int s = 0; s < Seq1601::allStages; ++s)
                seq.setGate(b, s, s < static_cast<int>(bits.size()) && bits[static_cast<std::size_t>(s)] == '1');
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
            synth.pattern(v).add(step, pitch, length, velocity);
        } else if (kind == "glide") {
            int v = -1, step = 0, velocity = 100;
            if (!(fields >> v >> step >> velocity) || v < 0 || v >= SynthPlayer::voiceCount)
                continue;
            std::vector<float> line;
            float semitone = 0.0f;
            while (fields >> semitone) line.push_back(semitone);
            if (!line.empty()) synth.pattern(v).addGlide(step, line, velocity, false);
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
                if (Parameter* param = params.find(id))
                    setIfChanged(*param, value);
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
    // An older file's DRIVE inserts: MODEL was a value on six models' scale; the same model on seven's
    if (!driveSeven)
        for (int i = 0; i < params.count(); ++i) {
            const Parameter& type = params.at(i);
            if (type.role() != ParamRole::fxType || type.intValue() != fx::drive) continue;
            const std::string& id = type.id();
            if (id.size() < 5 || id.compare(id.size() - 5, 5, ".type") != 0) continue;
            if (Parameter* model = params.find(id.substr(0, id.size() - 5) + ".p1"))
                setIfChanged(*model, static_cast<float>(std::clamp(static_cast<int>(std::lround(model->value() * 5.0f)), 0, 5)) / 6.0f);
        }
    if (pool == oldPool || !mixerCounted || mixerTracks == oldTrackCount(false, true))
        growMixer(pool == oldPool, oldTrackCount(pool == oldPool, mixerCounted), true);
    else if (mixerTracks == preGroupTrackCount)   // from before the groups: what counts past the tracks moved up
        growMixer(false, mixerTracks, false);
    if (drumTabs)
        drumTabs->prune(sequencer);
    if (!videoText.empty())
        video.setRoutingText(videoText);
    mark();
}

void Session::growMixer(bool pooled, int oldMixerTracks, bool pifMissing)
{
    // the mod routes' effect slots
    for (int i = 0; i < params.count(); ++i) {
        Parameter& param = params.at(i);
        const std::string& id = param.id();
        if (id.rfind("mod.route.", 0) == 0 && id.size() > 5 && id.compare(id.size() - 5, 5, ".slot") == 0 && param.intValue() >= 0)
            setIfChanged(param, static_cast<float>(grownSlot(param.intValue(), pooled, oldMixerTracks, pifMissing)));
    }
    // VACMOD's and the 2K2M's TRACK (their P12): a share of the list of every mixer track, which
    // is longer now - the same track at its new number, at its place in the longer list
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& type = params.at(i);
        if (type.role() != ParamRole::fxType || (type.intValue() != fx::vacmod && type.intValue() != fx::tube2k2m)) continue;
        const std::string& id = type.id();
        if (id.size() < 5 || id.compare(id.size() - 5, 5, ".type") != 0) continue;
        Parameter* track = params.find(id.substr(0, id.size() - 5) + ".p12");
        if (!track) continue;
        const int old = std::clamp(static_cast<int>(std::lround(track->value() * static_cast<float>(oldMixerTracks - 1))), 0, oldMixerTracks - 1);
        setIfChanged(*track, static_cast<float>(grownTrack(old, pooled, pifMissing)) / static_cast<float>(ChannelMixer::trackCount - 1));
    }
}
