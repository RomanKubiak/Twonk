#pragma once

/// @file Describe.hpp
/// @brief What the modular cell says it is: every module's values, places, cables and lamps (the panel's test has them too).
#include "Bxr.hpp"
#include "Baby.hpp"
#include "Collide4.hpp"
#include "Decay.hpp"
#include "Faust.hpp"
#include "MidiCv.hpp"
#include "Own.hpp"
#include "Rack.hpp"
#include "Scope.hpp"
#include "Spin.hpp"
#include "Utility.hpp"
#include "WiardControl.hpp"
#include "WiardVoice.hpp"

namespace rack {

inline const Panel& panelOf(Kind kind)
{
    static const std::array<Panel, kinds> all{collidePanel(), midiCvPanel(), multPanel(), audioIoPanel(), cvMidiPanel(), bxrPanel(),
                                              faustPanel(vco), faustPanel(vcf), faustPanel(adsr), faustPanel(lfo), faustPanel(vca), faustPanel(mixer), faustPanel(filters), scopePanel(), decayPanel(), faustPanel(bbd), spinPanel(),
                                              babyPanel(), envelatorPanel(), borgPanel(), mixolatorPanel(), wogglePanel(), ownPanel(),
                                              sequantizerPanel(), jagPanel(), classicPanel(), cityPanel(), omniPanel()};   // in Kind's order
    return all[static_cast<std::size_t>(kind)];
}
inline const Layout& layout()
{
    static const Layout made;
    return made;
}
inline std::string outName(int code)
{
    if (code <= 0 || code >= codes) return "-";
    const Place& p = list[(code - 1) / outsEach];
    const std::vector<Jack>& outs = panelOf(p.kind).outs;
    const std::size_t o = static_cast<std::size_t>((code - 1) % outsEach);
    return o < outs.size() ? std::string(p.name) + " " + outs[o].label : "-";
}

inline void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "99E");
    d.instances = 1;
    cell::setCategory(d, "modular");
    cell::setAudio(d, 4, 8, 0, 4);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiChannelPressure | cell::midiPitchBend, cell::midiNote | cell::midiControl);
    const auto add = [&d](const Place& place, const Value& v) {
        const std::string id = std::string(place.id) + "." + v.id;
        const int n = v.count();
        if (n == 0) return cell::addParam(d, id.c_str(), v.label, place.name, v.min, v.max, v.def);
        cell::addOption(d, id.c_str(), v.label, place.name, {v.names[0]}, static_cast<int>(v.def));
        cell::ParamInfo& p = d.params[d.paramCount - 1];   // the rest of its names
        for (int i = 1; i < n; ++i) std::snprintf(p.optionNames[i], cell::textSize, "%s", v.names[static_cast<std::size_t>(i)]);
        p.options = static_cast<std::uint32_t>(n), p.max = static_cast<float>(n - 1);
    };
    for (const Place& place : list)
        for (const Value& v : panelOf(place.kind).knobs) add(place, v);
    for (const Place& place : list) {
        const Panel& p = panelOf(place.kind);
        cell::addParam(d, (std::string(place.id) + ".at").c_str(), "PLACE", place.name, 0, 100, 0);
        for (const Value& v : p.settings) {
            add(place, v);
            if (place.kind == own && v.id[0] == 'k') d.params[d.paramCount - 1].follows = 1;   // -1: as the folder's program has it
        }
        for (const Jack& j : p.ins) cell::addParam(d, (std::string(place.id) + "." + j.id + ".from").c_str(), j.label, place.name, 0, static_cast<float>(codes - 1), 0);
        for (const Jack& j : p.outs) cell::addMeter(d, (std::string(place.id) + "." + j.id).c_str(), cell::latest);
    }
    cell::addParam(d, "note", "KEYS FROM", "RACK", 0, 96, 48);
    cell::addParam(d, "velocity", "VELOCITY", "RACK", 1, 127, 100);
    for (const FaustProgram& f : faustPrograms) cell::addParam(d, (std::string("faust.") + f.id).c_str(), "YOUR FILE", "FAUST", 0, 1, 1);   // 0: the built-in one plays all the same
    cell::addParam(d, "fv.page", "PAGE", "FV-1", 0, spin::places / 8 - 1, 0);
    for (int i = 1; i <= 8; ++i) cell::addParam(d, ("fv.n" + std::to_string(i)).c_str(), "NAME", "FV-1", 0, 1, 0);   // their texts are the names on that page
    for (const char* id : {"co1.level", "co2.level", "co1.over", "co2.over", "io1.p1", "io1.p2", "io1.p3", "io1.p4", "bx1.l1", "bx1.l2", "bx2.l1", "bx2.l2"}) cell::addMeter(d, id, cell::level);
    for (const char* id : {"sc1.hz1", "sc1.hz2", "sc2.hz1", "sc2.hz2", "dc1.count", "dc1.each", "dc2.count", "dc2.each"}) cell::addMeter(d, id, cell::latest);
    for (const Place& place : list)
        for (const char* l : panelOf(place.kind).lamps) cell::addMeter(d, (std::string(place.id) + "." + l).c_str(), cell::latest);
}

}  // namespace rack
