#include "App.hpp"

#include "DRUMS/DrumMachines.hpp"
#include "AUDIO/Effects.hpp"
#include "InUse.hpp"
#include "ParamPath.hpp"
#include "99E/Rack99.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

/// @file AppPaths.cpp
/// @brief What the pickers of parameters and signals offer: only what the session has, each by its path.

namespace {

/// @brief The number a place ends in, "track.12" -> 12; 0 without one.
int numberOf(const std::string& place)
{
    const std::size_t at = place.find_last_not_of("0123456789") + 1;
    return at < place.size() ? std::atoi(place.c_str() + at) : 0;
}

bool starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

bool ends(const std::string& s, const std::string& with) { return s.size() >= with.size() && s.compare(s.size() - with.size(), with.size(), with) == 0; }

/// @brief Values that say what there is, or how a page looks: nothing to play or to modulate.
bool housekeeping(const std::string& id)
{
    for (const char* tail : {".here", ".look", ".fold", ".colour"})
        if (ends(id, tail)) return true;
    if (starts(id, "poly.") && ends(id, ".synth")) return true;
    if (!ends(id, ".type")) return false;   // which chip or effect; a cell has values called that too
    const std::string of = id.substr(0, id.size() - 5), last = of.substr(of.rfind('.') + 1);
    return starts(id, "chip.") || (starts(last, "fx") && last.find_first_not_of("0123456789", 2) == std::string::npos);
}

/// @brief Values of one name in one place ("DECAY") told apart by the ends of their ids: "DECAY (AMPDECAY)".
widgets::PathEntries distinct(widgets::PathEntries list)
{
    std::unordered_map<std::string, std::vector<std::size_t>> same;
    for (std::size_t i = 0; i < list.size(); ++i) same[parampath::text(list[i].path)].push_back(i);
    for (const auto& [text, which] : same) {
        if (which.size() < 2) continue;
        for (int parts = 1; parts <= 4; ++parts) {   // as much of the ids as it takes
            std::vector<std::string> tails;
            for (const std::size_t i : which) {
                std::size_t at = list[i].key.size();
                for (int k = 0; k < parts && at != std::string::npos && at > 0; ++k) at = list[i].key.rfind('.', at - 1);
                std::string tail = parampath::upper(list[i].key.substr(at == std::string::npos ? 0 : at + 1));
                std::replace(tail.begin(), tail.end(), '.', ' ');
                tails.push_back(std::move(tail));
            }
            std::vector<std::string> sorted = tails;
            std::sort(sorted.begin(), sorted.end());
            if (parts < 4 && std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) continue;
            for (std::size_t k = 0; k < which.size(); ++k)
                if (std::string& name = list[which[k]].path.back(); name != tails[k]) name += " (" + tails[k] + ")";
            break;
        }
    }
    return list;
}

}  // namespace

bool App::placeInUse(const std::string& place, const InUse& self)
{
    static const std::unordered_map<std::string, int> strips = [] {
        std::unordered_map<std::string, int> m;
        for (int t = Sequencer::poolSize; t < ChannelMixer::trackCount; ++t) m.emplace(mixerTrackOwner(t), t);
        return m;
    }();
    const int n = numberOf(place);
    if (starts(place, "track.")) return sequencer.isActive(n);
    if (starts(place, "tb303.")) {   // always on the ACID page: in use once anything was set on it, or while it sounds
        const Parameter* power = params.find(place + ".power");
        const LevelMeter::Reading level = engine.trackLevels(ChannelMixer::tb303Track(n - 1));
        return (!power || power->boolValue()) && (self.touched(place) || std::max(level.peak[0], level.peak[1]) > 1e-4f);
    }
    if (place == "input") return engine.inputChannels() > 0 && self.touched(place);
    if (const auto strip = strips.find(place); strip != strips.end())   // an input is off until it is turned up
        return mixerStripShown(strip->second) && (!ChannelMixer::isInputTrack(strip->second) || self.touched(place));
    if (const int m = drm::find(place); m >= 0) return drm::here(m);
    if (place == e99::prefix) return e99::now().here;
    if (place == "sfx") return mixerStripShown(ChannelMixer::gameTrack());
    if (place == "tascam") return tascam.present();
    if (starts(place, "out.")) return 2 * n <= std::max(2, static_cast<int>(engine.outputChannels()));
    if (starts(place, "synth.v")) return self.touched(place) || (n >= 1 && n <= SynthPlayer::voiceCount && !synthPlayer.pattern(n - 1).notes().empty());
    if (starts(place, "evo.")) return n >= 1 && n <= EvolverLink::unitCount && evolverLink.isConnected(n - 1);
    if (starts(place, "ctrlr.")) {   // an editor that sends to something there is
        const int to = ctrlrView.destinationOf(place.substr(6));
        const std::vector<int> there = MidiHub::outputChoices(MidiHub::off);
        return to != MidiHub::off && std::find(there.begin(), there.end(), to) != there.end() && destinationHere(to);
    }
    if (starts(place, "mod.")) {   // an LFO or envelope that drives something; a route that is one
        if (starts(place, "mod.route.")) {
            const Parameter *src = params.find(place + ".src"), *slot = params.find(place + ".slot");
            return src && slot && src->intValue() > 0 && slot->intValue() >= 0;
        }
        const bool lfo = starts(place, "mod.lfo.");
        for (const ModMatrix::Route& r : modMatrix.routes())
            if (r.source == "sig:" + place.substr(4)) return true;
        for (int k = 0; k < ModEngine::routeCount; ++k)
            if (const Parameter* src = params.find("mod.route." + std::to_string(k + 1) + ".src"); src && src->intValue() == n + (lfo ? 0 : ModEngine::lfoCount)) return true;
        return false;
    }
    if (place == "video") return video.link() == VideoControl::Link::online;
    if (starts(place, "video.")) {
        if (const std::size_t mod = place.find(".mod."); mod != std::string::npos) return n < video.routeCount(video.slotOf(place.substr(0, mod)));
        if (starts(place, "video.param.")) return video.current() && n < static_cast<int>(video.current()->params.size());
        const Parameter* on = params.find(place);   // a post effect
        return !on || on->boolValue();
    }
    return true;
}

InUse App::inUse()
{
    return InUse(params, [this](const std::string& place, const InUse& self) { return placeInUse(place, self); });
}

bool App::offered(const InUse& use, const Parameter& p)
{
    const std::string& id = p.id();
    if (p.retired() || housekeeping(id)) return false;
    if (starts(id, "in.") && !tascam.present() && (id.find(".hw.") != std::string::npos || id.find(".mon") != std::string::npos)) return false;
    if (p.role() == ParamRole::drumSound) {   // a drum synth has the values of all its models: the one it plays
        const int model = DrumSynth::modelOf(p.index() % DrumSynth::paramCount);
        const Parameter* chosen = params.find(id.substr(0, id.find(".synth.")) + ".synth.model");
        if (model >= 0 && chosen && chosen->intValue() != model) return false;
    }
    return use.has(p);
}

const parampath::Names& App::pathNames()
{
    if (names.strip) return names;
    names.track = [this](int t) {
        if (Sequencer::kindOf(t) == Sequencer::Kind::machine) return x0xView.trackNames(t).title;
        const std::string sound = t < static_cast<int>(sequencer.tracks().size()) ? x0xView.trackNames(t).title : std::string();
        const std::string n = std::to_string(t + 1);
        return "TRK " + n + (sound.empty() || sound == n ? "" : " " + sound);
    };
    names.strip = [this](int t) {
        if (t < Sequencer::poolSize) return names.track(t);
        if (ChannelMixer::isGroupTrack(t)) {
            const std::size_t g = static_cast<std::size_t>(t - ChannelMixer::groupTrack(0));
            return "GROUP " + std::to_string(g + 1) + (groupNames[g].empty() ? "" : " " + groupNames[g]);
        }
        if (ChannelMixer::isInputTrack(t)) {
            bool stereo = false;
            engine.inputStrip(ChannelMixer::inputOf(t), stereo);
            return ChannelMixer::inputStripName(ChannelMixer::inputOf(t), stereo);
        }
        return ChannelMixer::isChipTrack(t) ? names.place(mixerTrackOwner(t)) : ChannelMixer::trackName(t);
    };
    names.place = [this](const std::string& place) -> std::string {
        const std::size_t dot = place.rfind('.');
        if (place.compare(dot + 1, 2, "fx") == 0) {
            const Parameter* type = params.find(place + ".type");
            return type && type->intValue() > 0 ? fx::typeInfo(type->intValue()).name : "";
        }
        const int n = numberOf(place);
        if (starts(place, "chip.") && n >= 1 && n <= ChipRack::slots) return "CHIP " + std::to_string(n) + " " + chip::typeName(engine.chips().type(n - 1));
        if (starts(place, "drone.")) return n == 1 ? "DRONE" : "SWARM";
        if (starts(place, "evo.")) return std::string("EVOLVER ") + static_cast<char>('A' + n - 1);
        if (starts(place, "video.param."))
            return video.current() && n < static_cast<int>(video.current()->params.size()) ? video.current()->params[static_cast<std::size_t>(n)].label : "";
        for (int k = 0; k < synths::kinds; ++k)   // "WASP", and "WASP 2" from the second
            for (int i = 0; i < synths::each; ++i)
                if (place == synths::owner(k, i)) return synths::name(k, i);
        return "";
    };
    names.label = [this](const Parameter& p) -> std::string {
        if (p.role() == ParamRole::chipParam) {   // registered before the chip is known
            const std::vector<chip::ParamSpec>& specs = chip::params(engine.chips().type(p.index() / chip::maxParams));
            const int k = p.index() % chip::maxParams;
            return k < static_cast<int>(specs.size()) ? std::string(specs[static_cast<std::size_t>(k)].label) : "";
        }
        return XyPad::isPointParam(p.id()) ? XyPad::pointLabel(p.id()) : "";
    };
    return names;
}

parampath::Path App::sourcePath(const ModSource& s)
{
    if (s.param) return parampath::of(*s.param, pathNames());
    const std::string& k = s.key;
    if (starts(k, "seq.trk.")) {
        const int t = std::atoi(k.c_str() + 8);
        const std::string what = ends(k, ".hit") ? "HIT" : "POSITION";
        const int machine = t >= Sequencer::machineBase ? drm::machineOfTrack(t - Sequencer::machineBase) : drm::machines;
        if (machine < drm::machines) return {"DRUMS", drm::list[machine].name, pathNames().track(t), what};
        return {"DRUMS", parampath::upper(pathNames().track(t)), what};
    }
    if (s.group == "303") return {"ACID", std::string("303-") + k[4], s.label.substr(s.label.find(' ') + 1)};
    if (starts(k, "pad.")) return {"CONTROLLERS", s.group, s.label + (s.there ? "" : " (NOT CONNECTED)")};
    return {s.group, s.label};
}

bool App::sourceInUse(const InUse& use, int i)
{
    const ModSource& s = modSources.at(i);
    if (!modSources.listed(i)) return false;
    if (s.param) return offered(use, *s.param);
    if (starts(s.key, "seq.trk.")) return use.place("track." + std::to_string(std::atoi(s.key.c_str() + 8)));
    if (s.group == "303") return use.place(std::string("tb303.") + s.key[4]);
    return true;
}

parampath::Path App::routePath(const std::string& key)
{
    if (key.empty()) return {"OFF"};
    const std::string id = key.substr(key.find(':') + 1);
    if (starts(key, "param:")) {
        const Parameter* p = params.find(id);
        return p ? parampath::of(*p, pathNames()) : parampath::Path{"NOT THERE NOW", id};
    }
    if (starts(key, "sig:lfo.") || starts(key, "sig:env.")) return {"MOD", (starts(id, "lfo") ? "LFO " : "ENV ") + id.substr(4)};
    if (starts(key, "sig:")) {
        const int i = modSources.find(id);
        return i >= 0 ? sourcePath(modSources.at(i)) : parampath::Path{"NOT THERE NOW", id};
    }
    for (const auto& list : {ModMatrix::controlSources(), ModMatrix::controlDestinations()})
        for (const ModMatrix::Endpoint& e : list)
            if (e.key == key) return {"HARDWARE", e.label};
    return {"NOT THERE NOW", id};
}

bool App::controlHere(const std::string& key) const
{
    const ControlProbe::Snapshot s = controlProbe.snapshot();
    if (starts(key, "ctl:neo")) return s.neoPresent;
    if (starts(key, "ctl:hat.") || starts(key, "ctl:dac.")) return s.hatPresent;
    return s.adcPresent;
}

widgets::PathEntries App::routeSources()
{
    const InUse use = inUse();
    widgets::PathEntries out{{"", {"OFF"}}};
    for (const char* kind : {"lfo", "env"})
        for (int i = 0; i < (kind[0] == 'l' ? ModEngine::lfoCount : ModEngine::envCount); ++i) {
            const std::string key = std::string("sig:") + kind + "." + std::to_string(i + 1);
            out.push_back({key, routePath(key)});
        }
    for (int i = 0; i < modSources.count(); ++i)   // the signals; a parameter that is a setting makes no source
        if (!modSources.at(i).param && sourceInUse(use, i)) out.push_back({"sig:" + modSources.at(i).key, sourcePath(modSources.at(i))});
    for (int i = 0; i < params.count(); ++i)
        if (const Parameter& p = params.at(i); ModMatrix::isSourceParam(p.id()) && offered(use, p)) out.push_back({"param:" + p.id(), routePath("param:" + p.id())});
    for (const ModMatrix::Endpoint& e : ModMatrix::controlSources())
        if (controlHere(e.key)) out.push_back({e.key, routePath(e.key)});
    return out;
}

widgets::PathEntries App::routeTargets()
{
    const InUse use = inUse();
    widgets::PathEntries out{{"", {"OFF"}}};
    for (int i = 0; i < params.count(); ++i)
        if (const Parameter& p = params.at(i); ModMatrix::isTargetParam(p) && offered(use, p)) out.push_back({"param:" + p.id(), parampath::of(p, pathNames())});
    for (const ModMatrix::Endpoint& e : ModMatrix::controlDestinations())
        if (controlHere(e.key)) out.push_back({e.key, routePath(e.key)});
    return distinct(std::move(out));
}

widgets::PathEntries App::pictureSources()
{
    const InUse use = inUse();
    widgets::PathEntries out;
    for (int i = 0; i < modSources.count(); ++i)
        if (sourceInUse(use, i)) out.push_back({modSources.at(i).key, sourcePath(modSources.at(i))});
    return distinct(std::move(out));
}

widgets::PathEntries App::noteEvents()
{
    const InUse use = inUse();
    widgets::PathEntries out;
    for (int i = 0; i < params.count(); ++i)
        if (const Parameter& p = params.at(i); offered(use, p) && ModMatrix::isTargetParam(p) && !starts(p.id(), "video.") && !starts(p.id(), "synth.v"))
            out.push_back({p.id(), parampath::of(p, pathNames())});
    return distinct(std::move(out));
}

void App::printPaths()
{
    const auto print = [](const char* what, const widgets::PathEntries& list) {
        std::printf("%s (%zu)\n", what, list.size());
        for (const widgets::PathEntry& e : list) std::printf("  %s\t%s\n", parampath::text(e.path).c_str(), e.key.c_str());
    };
    print("SOURCES", routeSources());
    print("TARGETS", routeTargets());
    print("EVENTS", noteEvents());
    print("PICTURE", pictureSources());
    std::fflush(stdout);
}
