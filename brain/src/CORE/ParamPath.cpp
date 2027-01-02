#include "ParamPath.hpp"

#include "MIXER/ChannelMixer.hpp"
#include "Parameters.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>

/// @file ParamPath.cpp
/// @brief See ParamPath.hpp.

namespace parampath {

namespace {

bool number(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; }); }

Path split(const std::string& s, char by)
{
    Path out;
    for (std::size_t at = 0; at <= s.size();) {
        const std::size_t end = std::min(s.find(by, at), s.size());
        if (end > at) out.push_back(s.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

Path join(Path a, const Path& b)
{
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

/// @brief The mixer track whose values start with @p owner, or -1.
int stripOf(const std::string& owner)
{
    static const std::unordered_map<std::string, int> all = [] {
        std::unordered_map<std::string, int> m;
        for (int t = 0; t < ChannelMixer::trackCount; ++t) m.emplace(mixerTrackOwner(t), t);
        return m;
    }();
    const auto it = all.find(owner);
    return it == all.end() ? -1 : it->second;
}

/// @brief The page a family of values is set on, and what one of them is called: with its number after a name
///        ending in a space or a dash.
struct Family {
    const char* id;
    const char* page;
    const char* name;
};
constexpr Family families[] = {
    {"tb303", "ACID", "303-"}, {"proone", "ACID", "PRO-ONE "}, {"wasp", "ACID", "WASP "}, {"pif", "ACID", "PIF "}, {"laika", "ACID", "LAIKA "},
    {"lama", "ACID", "ACID LAMA "}, {"vcs3", "ACID", "VCS3 "}, {"mangler", "ACID", "MANGLER "}, {"avr", "ACID", "AVR "}, {"mc202", "ACID", "MC-202"}, {"poly", "POLY", "POLY "}, {"chip", "CHIP", "CHIP "}, {"drone", "DRONE", "DRONE "},
    {"partials", "DRONE", "PARTIALS"}, {"slicer", "LOOP", "SLICER"}, {"evo", "EVO", "EVOLVER "}, {"synth", "NOTES", "ROLL VOICE "},
    {"seq1601", "NOTES", "1601 "}, {"game", "CHIP", "GAME"},
};

/// @brief What the strip has of @p rest, the id after its owner's: the folder and the name; empty: not the strip's.
Path ofStrip(const std::string& owner, const Path& rest, const std::string& label, const Names& names)
{
    const std::string& first = rest.front();
    if (first.size() > 2 && first.compare(0, 2, "fx") == 0 && number(first.substr(2))) {
        const std::string what = names.place ? names.place(owner + "." + first) : "";
        return {"FX" + first.substr(2) + (what.empty() ? "" : " " + what), label};
    }
    if (first == "eq" || first == "comp") return {first == "eq" ? "EQ" : "COMP", rest.back() == "on" ? "ON" : label};
    if ((first == "send" || first == "pre") && rest.size() == 2) return {"SENDS", (first == "send" ? "SEND " : "PRE ") + upper(rest[1])};
    if (first == "hw" || first == "mon" || first == "monsolo") return {"US-16X08", label};
    static const char* const own[] = {"level", "pan", "mute", "solo", "trim", "phase", "out", "group", "fold", "colour"};
    if (rest.size() == 1 && std::find(std::begin(own), std::end(own), first) != std::end(own)) return {"CHANNEL", label};
    return {};
}

/// @brief The part of a drum model a value is of, from the middle of its id: "ra.o1.shape" -> {"OSC 1"}.
Path drumPart(const Path& id)
{
    if (id.size() < 6 || id[2] != "synth") return {};
    static const std::unordered_map<std::string, const char*> words = {
        {"o", "OSC"}, {"e", "ENV"}, {"f", "FILTER"}, {"flt", "FILTER"}, {"dist", "DISTORTION"}, {"hum", "HUMAN"}, {"mod", "MODULATION"},
        {"trem", "TREMOLO"}, {"vib", "VIBRATO"}, {"vol", "VOLUME"}};
    std::string out;
    for (std::size_t i = 4; i + 1 < id.size(); ++i) {
        const std::size_t digit = std::min(id[i].find_first_of("0123456789"), id[i].size());
        const std::string word = id[i].substr(0, digit), n = id[i].substr(digit);
        const auto known = words.find(word);
        const std::string name = word == "l" ? (id[3] == "gk" ? "LAYER" : "LFO") : known != words.end() ? std::string(known->second) : upper(word);
        out += (out.empty() ? "" : " ") + name + (n.empty() ? "" : " " + n);
    }
    return {out};
}

}  // namespace

std::string upper(std::string s)
{
    for (char& c : s) c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string text(const Path& path)
{
    std::string out;
    for (const std::string& p : path) out += (out.empty() ? "" : " > ") + p;
    return out;
}

Path of(const Parameter& param, const Names& names)
{
    const Path part = split(param.id(), '.');
    std::string label = names.label ? names.label(param) : "";
    label = upper(label.empty() ? param.label() : label);
    if (label.empty() && !part.empty()) label = upper(part.back());
    const auto named = [&](const std::string& place, const std::string& otherwise) {
        const std::string n = names.place ? names.place(place) : "";
        return n.empty() ? otherwise : upper(n);
    };
    if (!param.group().empty()) return join(split(upper(param.group()), '/'), {label});
    if (part.size() < 2) return {"OTHER", label};
    const std::string& family = part[0];
    const std::string two = family + "." + part[1];

    // the mixer's: a strip's, a bus's, the input's, the master's, the outputs'
    const int strip = part.size() > 2 ? stripOf(two) : -1;
    const bool bus = family == "bus" && part.size() > 2, whole = family == "master" || family == "input";
    if (strip >= 0 || bus || whole) {
        const Path rest(part.begin() + (whole ? 1 : 2), part.end());
        const std::string name = whole ? upper(family) : bus ? "BUS " + upper(part[1]) : names.strip ? upper(names.strip(strip)) : upper(two);
        if (const Path in = ofStrip(whole ? family : two, rest, label, names); !in.empty()) return join({"MIXER", name}, in);
    }
    if (family == "out") {
        if (part.size() < 3 || !number(part[1])) return {"MIXER", "OUTPUTS", label};
        const int pair = std::atoi(part[1].c_str());
        return {"MIXER", "OUTPUTS", "OUT " + std::to_string(2 * pair - 1) + "-" + std::to_string(2 * pair), label};
    }
    if (family == "tascam") return {"MIXER", "US-16X08", label};

    if (family == "track" && part.size() > 2) {
        const int t = std::atoi(part[1].c_str());
        const std::string& kind = part[2];
        const std::string name = names.track ? upper(names.track(t)) : "TRK " + std::to_string(t + 1);
        const std::string folder = kind == "length" || kind == "division" || kind == "swing" ? "STEPS" : kind == "groove" ? "GROOVE" : kind == "midi" ? "MIDI" : "SOUND";
        const int machine = t >= Sequencer::machineBase ? drm::machineOfTrack(t - Sequencer::machineBase) : drm::machines;
        return machine < drm::machines ? Path{"DRUMS", drm::list[machine].name, name, folder, label} : join(join({"DRUMS", name, folder}, drumPart(part)), {label});
    }

    const Path section = split(upper(param.section()), '/');   // the panel's box, for a cell's value
    if (!section.empty())   // whose first word a cell's label starts with (CellRack::bind): said once
        if (const std::string word = section.front().substr(0, section.front().find(' ')) + " "; label.size() > word.size() && label.rfind(word, 0) == 0) label.erase(0, word.size());
    if (const int m = drm::find(family); m >= 0) return join(join({"DRUMS", drm::list[m].name}, section), {label});
    if (family == "e99") return join(join({"99\xE2\x82\xAC"}, section.empty() ? Path{"RACK"} : section), {label});
    if (family == "transport") return {"TRANSPORT", label};
    if (family == "xypad") return {"XY PAD", label};
    if (family == "sfx" && part.size() > 2) return {"CHIP", "GAME SFX", upper(part[1]), label};
    if (family == "mod" && part.size() > 3) {
        const Path to{"MOD", upper(part[1]) + " " + part[2]};
        const bool stage = part.size() > 4 && part[3][0] == 's' && number(part[3].substr(1));
        return stage ? join(to, {"STAGE " + part[3].substr(1), label}) : join(to, {label});
    }
    if (family == "video") {
        if (part[1] == "param" && part.size() > 2) {
            const std::string value = named(two + "." + part[2], label);
            return {"VJ", "SHADER", part.size() > 3 ? value + " ROUTE " + std::to_string(std::atoi(part.back().c_str()) + 1) : value};
        }
        return part[1] == "fx" ? Path{"VJ", "EFFECTS", label} : Path{"VJ", label};
    }

    for (const Family& f : families) {
        if (family != f.id || part.size() < 3) continue;
        const std::string n = f.name;
        const bool many = n.back() == ' ' || n.back() == '-';
        const std::size_t digit = part[1].find_first_of("0123456789");
        const Path to{f.page, named(two, many && digit != std::string::npos ? n + part[1].substr(digit) : n)};
        if (part[2] == "step" && part.size() > 4) return join(to, {"STEPS", "STEP " + part[3], label});
        if (part[2] == "rand") return join(to, {"RANDOM", label});
        if (part[2] == "midi" && part.size() > 3) return join(to, {"MIDI", label});
        if (part[2].rfind("mem", 0) == 0 && number(part[2].substr(3))) return join(to, {"SEQUENCER", label});
        return join(join(to, section), {label});
    }
    return {upper(family), label};
}

}  // namespace parampath
