#include "ParamLocks.hpp"

#include "../cells/machina/Models.hpp"
#include "CELLS/CellRack.hpp"
#include "DrumSynth.hpp"
#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "SAMPLER/SampleCc.hpp"
#include "SAMPLER/SamplePacks.hpp"
#include "TrackParams.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

/// @file ParamLocks.cpp
/// @brief What can be locked, and the locks on their way to the engine: see ParamLocks.hpp.

using namespace trackparams;

namespace {

/// @brief The controller of a sampler track's value, -1: it has none.
int ccOf(ParamRole role)
{
    switch (role) {
    case ParamRole::trackCutoff: return samplecc::cutoff;
    case ParamRole::trackReso: return samplecc::reso;
    case ParamRole::trackEnvA: return samplecc::attack;
    case ParamRole::trackEnvD: return samplecc::decay;
    case ParamRole::trackEnvS: return samplecc::sustain;
    case ParamRole::trackEnvR: return samplecc::release;
    default: return -1;
    }
}

/// @brief MACHINA's values are the same for every drum: which track's (0 up) and which of them @p id is, -1: not one.
int machinaValue(const std::string& id, int& track)
{
    static const std::string prefix = std::string(drm::list[drm::machina].id) + "." + drm::list[drm::machina].key + ".t";
    if (id.rfind(prefix, 0) != 0) return -1;
    char* end = nullptr;
    track = static_cast<int>(std::strtol(id.c_str() + prefix.size(), &end, 10)) - 1;
    if (track < 0 || track >= ma::tracks || *end != '.') return -1;
    const std::string what = end + 1;
    if (what == "model") return ma::oModel;
    if (what.size() == 2 && what[0] == 's' && what[1] >= '1' && what[1] <= '8') return ma::oSynth + what[1] - '1';
    return ma::perTrack;
}

/// @brief The name knob @p knob (0 up) has on the drum MACHINA's track @p track has now; "": it does nothing there.
std::string machinaKnob(const Parameters& params, int track, int knob)
{
    const Parameter* model = params.find(std::string(drm::list[drm::machina].id) + "." + drm::list[drm::machina].key + ".t" + std::to_string(track + 1) + ".model");
    std::istringstream names(ma::models[std::clamp(model ? model->intValue() : 0, 0, ma::modelCount - 1)].knobs);
    std::string word;
    for (int k = 0; k <= knob; ++k)
        if (!(names >> word)) return {};
    return word;
}

}  // namespace

std::vector<plock::Choice> ParamLocks::choices(int track) const
{
    std::vector<plock::Choice> out;
    const auto own = [&](int which, const char* label = nullptr) {
        const Parameter& p = params.at(trackParamIndex(track, which));
        std::string text = label ? label : p.label();
        for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        out.push_back({p.id(), text, "", true});
    };
    switch (Sequencer::kindOf(track)) {
    case Sequencer::Kind::sampler:
        own(pSound, "SOUND"), own(pVelocity, "VELOCITY"), own(pCutoff, "CUTOFF"), own(pReso, "RESO");
        own(pEnvA, "ATTACK"), own(pEnvD, "DECAY"), own(pEnvS, "SUSTAIN"), own(pEnvR, "RELEASE");
        break;
    case Sequencer::Kind::drumSynth: {
        const int model = std::clamp(params.at(trackParamIndex(track, pSynth + DrumSynth::model)).intValue(), 0, DrumSynth::modelCount - 1);
        for (int p = DrumSynth::firstParam(model); p < DrumSynth::firstParam(model) + DrumSynth::controlCount(model); ++p)
            if (DrumSynth::modelOf(p) == model) own(pSynth + p);
        break;
    }
    case Sequencer::Kind::machine: {
        const int slot = Sequencer::slotOf(track), machine = drm::machineOfTrack(slot);
        const drm::Sound* sound = drm::soundOf(slot);
        if (!sound) break;
        std::vector<plock::Choice> all = rack.machineChoices(machine);
        // the sounds' groups are in the sounds' order, where each has one of its own
        std::vector<std::string> groups;
        for (const plock::Choice& c : all)
            if (c.group != "OUTPUT" && c.group != "MULTI" && std::find(groups.begin(), groups.end(), c.group) == groups.end()) groups.push_back(c.group);
        const std::string mine = static_cast<int>(groups.size()) == drm::list[machine].soundCount ? groups[static_cast<std::size_t>(slot % drm::tracksEach)] : std::string();
        if (!mine.empty()) {
            out.push_back({params.at(trackParamIndex(track, pMachineVelocity)).id(), "VELOCITY", mine, true});
            for (plock::Choice& c : all) c.own = c.group == mine;
            std::stable_partition(all.begin(), all.end(), [](const plock::Choice& c) { return c.own; });
        } else {
            out.push_back({params.at(trackParamIndex(track, pMachineVelocity)).id(), "VELOCITY", "HIT", true});
        }
        for (plock::Choice& c : all) {
            int t = 0;
            if (const int v = machinaValue(c.id, t); v >= ma::oSynth && v < ma::oEffect) {
                c.label = machinaKnob(params, t, v - ma::oSynth);
                if (c.label.empty()) continue;
            }
            out.push_back(std::move(c));
        }
        break;
    }
    default: break;
    }
    return out;
}

std::string ParamLocks::name(int track, const std::string& id) const
{
    const Parameter* p = params.find(id);
    if (!p) return "?";   // its machine is not there (yet)
    int t = 0;
    const int v = machinaValue(id, t);
    std::string text;
    if (v >= ma::oSynth && v < ma::oEffect) {
        text = machinaKnob(params, t, v - ma::oSynth);
        if (text.empty()) text = "-";
    } else if (p->role() == ParamRole::cellParam) {
        text = p->label().substr(p->label().find(' ') + 1);   // without its group
    } else {
        text = p->label();
    }
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (v >= 0 && t != Sequencer::slotOf(track) % drm::tracksEach) text = std::to_string(t + 1) + " " + text;   // another track's
    return text;
}

std::string ParamLocks::text(int track, const std::string& id, float value) const
{
    const Parameter* p = params.find(id);
    if (!p) return "";
    const float x = inRange(*p, value);
    char out[32];
    int t = 0;
    if (machinaValue(id, t) == ma::oModel) return ma::models[std::clamp(static_cast<int>(x), 0, ma::modelCount - 1)].name;
    if (p->role() == ParamRole::trackSound) {
        const int machine = packs.clampMachine(params.at(trackParamIndex(track, pMachine)).intValue());
        const int sound = machine >= 0 ? packs.clampSound(machine, static_cast<int>(x)) : -1;
        return sound >= 0 ? packs.machines()[static_cast<std::size_t>(machine)].sounds[static_cast<std::size_t>(sound)].shortName : "-";
    }
    if (p->role() == ParamRole::drumSound) {
        DrumSynth::valueText(p->index() % DrumSynth::paramCount, x, out, sizeof out);
        return out;
    }
    if (p->kind() == ParamKind::option) {
        const std::size_t o = static_cast<std::size_t>(std::max(0.0f, x));
        return o < p->options().size() ? p->options()[o] : std::string();
    }
    if (ccOf(p->role()) >= 0) std::snprintf(out, sizeof out, "%.0f%%", static_cast<double>(x * 100.0f));
    else if (p->max() - p->min() < 5.0f) std::snprintf(out, sizeof out, "%.2f", static_cast<double>(x));
    else std::snprintf(out, sizeof out, p->min() < 0.0f && std::fabs(x) >= 0.5f ? "%+.0f" : "%.0f", static_cast<double>(std::fabs(x) < 0.5f ? 0.0f : x));
    return out;
}

float ParamLocks::standing(const std::string& id) const
{
    const Parameter* p = params.find(id);
    return p ? p->normalized() : 0.5f;
}

float ParamLocks::inRange(const Parameter& param, float value)
{
    const float x = param.min() + std::clamp(value, 0.0f, 1.0f) * (param.max() - param.min());
    return param.kind() == ParamKind::real ? x : std::round(x);
}

void ParamLocks::play(const Track& track, int index, int step, std::uint64_t from, std::uint64_t to) const
{
    if (to <= from || step < 0 || step >= plock::steps) return;
    const double length = static_cast<double>(to - from);
    for (const plock::Lane& lane : track.locks()) {
        const plock::Step& s = lane.step[static_cast<std::size_t>(step)];
        if (!s.on) continue;
        const Parameter* p = params.find(lane.param);
        if (!p || p->retired()) continue;
        const float x = inRange(*p, s.value);
        const int parts = std::clamp(s.ratchet, 1, Track::maxRatchet);
        for (int h = 0; h < parts; ++h) {
            const std::uint64_t at = from + static_cast<std::uint64_t>(std::llround(length * h / parts));
            const std::uint64_t end = parts == 1 ? to : from + static_cast<std::uint64_t>(std::llround(length * (h + 0.5) / parts));
            const std::uint32_t frames = static_cast<std::uint32_t>(std::max<std::uint64_t>(1, end - at));
            if (p->role() == ParamRole::cellParam) rack.machineLock(*p, x, at, frames);
            else if (p->role() == ParamRole::drumSound) engine.drumLock(Sequencer::slotOf(index), p->index() % DrumSynth::paramCount, x, at, frames);
            else if (const int cc = ccOf(p->role()); cc >= 0) engine.sampleLock(Sequencer::slotOf(index), cc, samplecc::from(std::clamp(s.value, 0.0f, 1.0f)), at, frames);
        }
    }
}

std::optional<float> ParamLocks::at(const Track& track, int step, const Parameter& param, double phase)
{
    std::optional<float> out;
    if (step < 0 || step >= plock::steps) return out;
    for (const plock::Lane& lane : track.locks()) {   // the last is the one heard, as with the others
        const plock::Step& s = lane.step[static_cast<std::size_t>(step)];
        if (s.on && lane.param == param.id() && plock::holdsAt(s.ratchet, phase)) out = inRange(param, s.value);
    }
    return out;
}
