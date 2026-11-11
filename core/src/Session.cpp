#include "Session.hpp"

#include "Parameters.hpp"
#include "SamplePacks.hpp"
#include "Sequencer.hpp"
#include "VideoControl.hpp"

#include <algorithm>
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

constexpr const char* laneNames[2] = {"sampler", "drumsynth"};

}  // namespace

Session::Session(Sequencer& sequencer, Parameters& params, SamplePacks& packs, VideoControl& video)
    : sequencer(sequencer)
    , params(params)
    , packs(packs)
    , video(video)
{
}

std::string Session::captureCore() const
{
    std::string out = "page " + std::to_string(sequencer.page()) + "\n";
    // the tracks in use, in their order; nothing else is written about the others
    for (int k = 0; k < 2; ++k) {
        out += std::string("lanes ") + laneNames[k];
        for (int track : sequencer.lane(k == 0 ? Sequencer::Kind::sampler : Sequencer::Kind::drumSynth))
            out += " " + std::to_string(track);
        out += "\n";
    }
    char number[32];
    for (int i = 0; i < params.count(); ++i) {
        const Parameter& param = params.at(i);
        if (param.id().rfind("video.", 0) == 0)
            continue;  // indexes into the Zero's catalog; the routing lines carry this by name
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
            out += '\n';
        }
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

void Session::apply(const std::string& body)
{
    std::vector<Track>& tracks = sequencer.tracks();
    for (Track& track : tracks)
        for (int s = 0; s < Track::maxSteps; ++s)
            track.stepAt(s) = Track::Step{};

    const int trackCount = static_cast<int>(tracks.size());
    // the lanes first, so the rest lands on tracks in use; a file from before tracks could be
    // added or removed has none and gets the start layout, which its track numbers match
    {
        bool found = false;
        std::istringstream scan(body);
        std::string line;
        while (std::getline(scan, line)) {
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
            found = true;
        }
        if (!found)
            sequencer.resetLanes();
    }
    std::string videoText;
    std::istringstream in(body);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("v ", 0) == 0) {
            videoText += line.substr(2) + "\n";
            continue;
        }
        std::istringstream fields(line);
        std::string kind;
        fields >> kind;
        if (kind == "page") {
            int page = 0;
            if (fields >> page)
                sequencer.setPage(page);
        } else if (kind == "param") {
            std::string id;
            float value = 0.0f;
            if (fields >> id >> value)
                if (Parameter* param = params.find(id))
                    setIfChanged(*param, value);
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
            }
            track.clampStep(s);
        }
    }
    if (!videoText.empty())
        video.setRoutingText(videoText);
    mark();
}
