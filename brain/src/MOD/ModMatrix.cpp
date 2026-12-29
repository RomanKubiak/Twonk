#include "ModMatrix.hpp"

#include "XyPad.hpp"
#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

/// @file ModMatrix.cpp
/// @brief The routes applied, and the lists of their ends.

namespace {

constexpr const char* paramPrefix = "param:";
constexpr const char* controlPrefix = "ctl:";

bool isControl(const std::string& key) { return key.rfind(controlPrefix, 0) == 0; }

/// Whether parameter @p id belongs to the effects: an insert slot ("track.3.fx2.p1"), a
/// channel strip's EQ or compressor ("bus.a.eq.p3"), or a send bus itself ("bus.c.level").
/// They make poor sources - nobody drives a filter from where a reverb's size is set - so
/// the source list leaves them out; as destinations they stay.
bool isEffectParam(const std::string& id)
{
    if (id.rfind("bus.", 0) == 0) return true;
    std::size_t start = 0;
    while (start <= id.size()) {
        const std::size_t end = std::min(id.find('.', start), id.size());
        const std::string part = id.substr(start, end - start);
        if (part == "eq" || part == "comp") return true;
        if (part.size() > 2 && part.compare(0, 2, "fx") == 0 &&
            std::all_of(part.begin() + 2, part.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
            return true;
        start = end + 1;
    }
    return false;
}
bool isParam(const std::string& key) { return key.rfind(paramPrefix, 0) == 0; }
bool isExternal(const std::string& key) { return key.rfind("oddy:", 0) == 0; }
bool isSignal(const std::string& key) { return key.rfind("sig:", 0) == 0; }
std::vector<ModMatrix::Endpoint> externalList;                    ///< see setExternal
std::function<void(const std::string&, float)> externalWriter;
std::vector<ModMatrix::Endpoint> signalList;                      ///< see setSignals
std::function<float(const std::string&)> signalReader;
int signalSets = 0;

/// A control's reading, 0..1; negative when it is not there to read.
float readControl(const std::string& key, const ModMatrix::ControlInputs& in)
{
    const std::string name = key.substr(4);
    if (name == "neoslider") return in.neoSlider ? in.neo : -1.0f;
    if (name.rfind("joy.a", 0) == 0) {
        const int a = name.back() - '0';
        return in.joystick && a >= 1 && a <= 3 ? in.ads[static_cast<std::size_t>(a)] : -1.0f;
    }
    if (name == "ads.a0") return in.joystick ? in.ads[0] : -1.0f;
    if (name.rfind("hat.ad", 0) == 0) {
        const int a = name.back() - '0';
        return in.hat && a >= 0 && a <= 7 ? in.hatIn[static_cast<std::size_t>(a)] : -1.0f;
    }
    return -1.0f;
}

void writeControl(const std::string& key, float value, ModMatrix::ControlOutputs& out)
{
    const std::string name = key.substr(4);
    if (name.rfind("neo.led.", 0) == 0) {
        const char c = name.back();
        const int i = c == 'r' ? 0 : (c == 'g' ? 1 : (c == 'b' ? 2 : -1));
        if (i >= 0) { out.led[static_cast<std::size_t>(i)] = value; out.ledSet[static_cast<std::size_t>(i)] = true; }
    } else if (name == "dac.a" || name == "dac.b") {
        const std::size_t i = name == "dac.a" ? 0 : 1;
        out.dac[i] = value;
        out.dacSet[i] = true;
    }
}

}  // namespace

const std::vector<ModMatrix::Endpoint>& ModMatrix::controlSources()
{
    static const std::vector<ModMatrix::Endpoint> list = {
        {"ctl:neoslider", "NEOSLIDER"},
        {"ctl:joy.a1", "JOYSTICK A1"}, {"ctl:joy.a2", "JOYSTICK A2"}, {"ctl:joy.a3", "JOYSTICK A3"},
        {"ctl:ads.a0", "ADS1115 A0"},
        {"ctl:hat.ad0", "AD/DA AD0"}, {"ctl:hat.ad1", "AD/DA AD1"}, {"ctl:hat.ad2", "AD/DA AD2"}, {"ctl:hat.ad3", "AD/DA AD3"},
        {"ctl:hat.ad4", "AD/DA AD4"}, {"ctl:hat.ad5", "AD/DA AD5"}, {"ctl:hat.ad6", "AD/DA AD6"}, {"ctl:hat.ad7", "AD/DA AD7"},
    };
    return list;
}

const std::vector<ModMatrix::Endpoint>& ModMatrix::controlDestinations()
{
    static const std::vector<ModMatrix::Endpoint> list = {
        {"ctl:neo.led.r", "NEOSLIDER LED RED"}, {"ctl:neo.led.g", "NEOSLIDER LED GREEN"}, {"ctl:neo.led.b", "NEOSLIDER LED BLUE"},
        {"ctl:dac.a", "AD/DA DAC A"}, {"ctl:dac.b", "AD/DA DAC B"},
    };
    return list;
}

bool ModMatrix::add()
{
    if (static_cast<int>(list.size()) >= maxRoutes) return false;
    list.emplace_back();
    return true;
}

void ModMatrix::remove(int index)
{
    if (index >= 0 && index < static_cast<int>(list.size())) list.erase(list.begin() + index);
}

bool ModMatrix::usesControls() const
{
    return std::any_of(list.begin(), list.end(), [](const Route& r) { return isControl(r.source) || isControl(r.destination); });
}

bool ModMatrix::usesHat() const
{
    const auto onHat = [](const std::string& key) { return key.rfind("ctl:hat.", 0) == 0 || key.rfind("ctl:dac.", 0) == 0; };
    return std::any_of(list.begin(), list.end(), [&](const Route& r) { return onHat(r.source) || onHat(r.destination); });
}

std::vector<ModMatrix::Endpoint> ModMatrix::sources(const Parameters& params)
{
    std::vector<Endpoint> out{{"", "OFF"}};
    out.insert(out.end(), controlSources().begin(), controlSources().end());
    out.insert(out.end(), signalList.begin(), signalList.end());   // LFOs, envelopes, clock, audio...
    for (int i = 0; i < params.count(); ++i)
        if (!params.at(i).retired() && isSourceParam(params.at(i).id())) {
            const std::string pad = XyPad::pointLabel(params.at(i).id());
            out.push_back({paramPrefix + params.at(i).id(), pad.empty() ? params.at(i).id() : pad});
        }
    return out;
}

bool ModMatrix::isSourceParam(const std::string& id)
{
    // the 1601s' outputs and gates: written by the sequencers, which is what makes them sources
    // and the X/Y pad's point, which the pad writes
    if (XyPad::isPointParam(id)) return true;
    return id.rfind("seq1601.", 0) == 0 && !isEffectParam(id);
}

void ModMatrix::setSignals(std::vector<Endpoint> sources, std::function<float(const std::string&)> reader)
{
    signalList = std::move(sources);
    signalReader = std::move(reader);
    ++signalSets;
}

float ModMatrix::readSignal(const std::string& key) { return signalReader ? signalReader(key) : -1.0f; }

int ModMatrix::signalsSet() { return signalSets; }

std::vector<ModMatrix::Endpoint> ModMatrix::destinations(const Parameters& params)
{
    std::vector<Endpoint> out{{"", "OFF"}};
    out.insert(out.end(), controlDestinations().begin(), controlDestinations().end());
    out.insert(out.end(), externalList.begin(), externalList.end());   // the board's, by voice
    for (int i = 0; i < params.count(); ++i) {
        if (isTargetParam(params.at(i))) out.push_back({paramPrefix + params.at(i).id(), params.at(i).id()});
    }
    return out;
}

bool ModMatrix::isTargetParam(const Parameter& param)
{
    // a sequencer's outputs (and the pad's point) are sources, written by them alone
    return !param.retired() && param.id().rfind("seq1601.", 0) != 0 && !XyPad::isPointParam(param.id());
}

void ModMatrix::setExternal(std::vector<Endpoint> destinations, std::function<void(const std::string&, float)> writer)
{
    externalList = std::move(destinations);
    externalWriter = std::move(writer);
}

void ModMatrix::evaluate(Parameters& params, const ControlInputs& inputs, ControlOutputs& outputs)
{
    for (Route& route : list) {
        if (route.source.empty() || route.destination.empty()) continue;
        float source = -1.0f;
        if (isControl(route.source)) {
            source = readControl(route.source, inputs);
        } else if (isSignal(route.source)) {
            source = signalReader ? signalReader(route.source) : -1.0f;
        } else if (isParam(route.source)) {
            if (const Parameter* p = params.find(route.source.substr(6))) source = p->normalized();
        }
        if (source < 0.0f) continue;   // not there to read
        source = std::clamp(source, 0.0f, 1.0f);

        // write only on a move, so a source at rest leaves the destination to the screen
        const bool moved = std::fabs(source - route.lastSource) > 1e-4f;
        const float amount = std::clamp(route.amount, -1.0f, 1.0f);
        const float out = std::clamp(amount >= 0.0f ? source * amount : 1.0f + source * amount, 0.0f, 1.0f);
        route.output = out;
        if (isControl(route.destination)) {
            writeControl(route.destination, out, outputs);   // outputs are held, so they are set every time
        } else if (moved && isExternal(route.destination)) {
            if (externalWriter) externalWriter(route.destination, out);
        } else if (moved && isParam(route.destination)) {
            if (Parameter* p = params.find(route.destination.substr(6)))
                if (std::fabs(p->normalized() - out) > 1e-5f) p->setNormalized(out);
        }
        if (moved) route.lastSource = source;
    }
}

std::string ModMatrix::capture() const
{
    std::string out;
    char amount[32];
    for (const Route& r : list) {
        std::snprintf(amount, sizeof amount, "%.4f", static_cast<double>(r.amount));
        out += "mod " + (r.source.empty() ? std::string("-") : r.source) + " " + amount + " " +
               (r.destination.empty() ? std::string("-") : r.destination) + "\n";
    }
    return out;
}

void ModMatrix::applyRecord(const std::string& fields)
{
    std::istringstream in(fields);
    Route r;
    if (!(in >> r.source >> r.amount >> r.destination)) return;
    if (r.source == "-") r.source.clear();
    if (r.destination == "-") r.destination.clear();
    r.amount = std::clamp(r.amount, -1.0f, 1.0f);
    if (static_cast<int>(list.size()) < maxRoutes) list.push_back(r);
}
