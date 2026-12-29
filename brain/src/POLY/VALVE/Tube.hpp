#pragma once

/// @file Tube.hpp
/// @brief A tube (or an op-amp) of the valve cell's: read from a small text file (tubes/README.txt), so that a new one needs no
///        build. The equations are the Metasonix cell's (src/MIXER/METASONIX/Tubes.hpp); a file has their numbers.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <variant>

#include "MIXER/METASONIX/Tubes.hpp"

namespace valve {

/// @brief A gas-filled tube (a thyratron): it strikes, passes what it is given at a small drop, and goes out.
struct Gas {
    double drop = 8.0;           ///< volts across it while it conducts
    double deionise = 75e-6;     ///< seconds until it can hold off its anode's voltage again
    double jitter = 0.0015;      ///< how much the striking voltage wanders from cycle to cycle (its share)
};

/// @brief An op-amp, by what is heard of it: how fast it is, how far it goes, and the step over nothing in its output.
struct OpAmp {
    double bandwidth = 3e6;      ///< hertz, at a gain of 1
    double slew = 13e6;          ///< volts a second
    double high = 13.5, low = -13.5;   ///< how far its output goes, on +-15 V
    double crossover = 0.0;      ///< volts its output stage has to pass where neither half conducts
};

/// @brief A diode, for a ring of four: SPICE's numbers.
struct Diode {
    double is = 2.5e-9, n = 1.75, rs = 0.6;
    /// @brief The current and its slope; straight on from where the resistance inside has taken over.
    void at(double v, double& i, double& g) const
    {
        const double vt = n * 0.02585, top = vt * std::log(vt / (rs + 1.0) / is + 1.0);
        const double e = is * std::exp(std::clamp(std::min(v, top) / vt, -60.0, 60.0));
        i = e - is, g = e / vt + 1e-12;
        if (v > top) i += g * (v - top);
    }
};
/// @brief A chip that multiplies: how far each input goes before it bends (volts), and what leaks past the null.
struct Multiplier { double signal = 10.0, carrier = 10.0, leakSignal = 0.003, leakCarrier = 0.003; };
/// @brief A transformer: where it begins and ends (hertz), and the volts at 50 Hz that saturate its core. 0: a wire.
struct Transformer { double low = 0.0, high = 0.0, full = 1.0; };

struct Tube {
    std::string name;
    std::variant<ms::Triode, ms::Pentode, ms::GatedBeam, Gas, OpAmp, Diode, Multiplier, Transformer> model = ms::Triode{};
    ms::Table table;
    double maxVolts = 300.0, maxWatts = 1.0;     ///< what its plate bears
    double current = 1e-3;                       ///< the most a stage of it is made to pass (amps)
    double supply = 150.0;                       ///< the supply it is given where the circuit is made for it
    double screen = 75.0;                        ///< ... and its screen's
    double emission = 30e-3;                     ///< the most its cathode can give, hot (amps)
    double heaterVolts = 6.3, heaterAmps = 0.3;
    double sections = 1.0;                       ///< in one bulb
    bool direct = false;                         ///< its heater is its cathode
    std::string error;                           ///< why the file is no tube; empty when it is one

    bool gas() const { return std::holds_alternative<Gas>(model); }
    bool opAmp() const { return std::holds_alternative<OpAmp>(model); }
    template <class T> bool is() const { return std::holds_alternative<T>(model); }
    bool vacuum() const { return triode() || is<ms::Pentode>() || is<ms::GatedBeam>(); }
    bool grids() const { return vacuum() && error.empty(); }
    /// @brief A letter for the panel: what it is.
    char letter() const { return !error.empty() ? '!' : triode() ? 'T' : gas() ? 'G' : opAmp() ? 'O' : is<Diode>() ? 'D' : is<Multiplier>() ? 'M' : is<Transformer>() ? 'X' : 'P'; }
    bool triode() const { return std::holds_alternative<ms::Triode>(model); }

    /// @brief The cathode's and the plate's current at a grid's and a plate's voltage over the cathode, with the
    ///        slopes of both. @p vs the screen's; under 0, it is tied to the plate and its current is the plate's.
    struct Point { double k, kg, kp, p, pg, pp; };
    Point at(double vg, double vp, double vs = -1.0) const
    {
        return std::visit([&](const auto& t) -> Point {
            using T = std::decay_t<decltype(t)>;
            if constexpr (!requires { t.tabulate(const_cast<ms::Table&>(table)); }) return {};
            else if constexpr (std::is_same_v<T, ms::Triode>) {
                const double v[2] = {vg, vp};
                double i[2], d[4];
                t.fast(v, table, i, d);
                return {i[1], d[2], d[3], i[1], d[2], d[3]};
            } else {
                const bool tied = vs < 0.0;
                const double v[3] = {vg, tied ? vp : vs, vp};
                double i[3], d[9];
                t.fast(v, table, i, d);
                const double k = i[1] + i[2], kg = d[3] + d[6], ks = d[4] + d[7], kp = d[5] + d[8];
                if (tied) return {k, kg, ks + kp, k, kg, ks + kp};
                return {k, kg, kp, i[2], d[6], d[8]};
            }
        }, model);
    }
    /// @brief What the grid itself takes when it is over the cathode.
    double grid(double vg) const
    {
        return std::visit([&](const auto& t) {
            double i = 0.0, d = 0.0;
            if constexpr (requires { t.gc; }) ms::gridOf(vg, t.gc, i, d);
            return i;
        }, model);
    }
    /// @brief The grid's voltage at which the cathode passes @p amps.
    double bias(double amps, double vp, double vs = -1.0) const
    {
        double low = -80.0, high = 10.0;
        for (int i = 0; i < 60; ++i) {
            const double mid = 0.5 * (low + high);
            (at(mid, vp, vs).k < amps ? low : high) = mid;
        }
        return 0.5 * (low + high);
    }
};

/// @brief A tube's file: "word value" a line, # begins a remark. A SPICE model's line of NAME=value pairs is read as
///        well (MU, EX, KG1, KP, KVB: Koren's triode, whose current is twice E^EX / KG1).
inline Tube parse(const std::string& text)
{
    Tube t;
    std::map<std::string, std::string> has;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        line = line.substr(0, line.find('#'));
        const bool pairs = line.find('=') != std::string::npos;
        std::replace(line.begin(), line.end(), '=', ' ');
        std::istringstream words(line);
        std::string key, value;
        const auto lower = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
        if (pairs) {   // each number belongs to the word before it
            std::string last;
            while (words >> value) {
                char* end = nullptr;
                std::strtod(value.c_str(), &end);
                if (end != value.c_str() && !last.empty()) has[lower(last)] = value;
                last = value;
            }
        } else if (words >> key && std::getline(words >> std::ws, value)) {
            value.erase(value.find_last_not_of(" \t\r") + 1);
            has[lower(key)] = value;
        }
    }
    const auto get = [&](const char* key, double otherwise, double low, double high) {
        const auto it = has.find(key);
        if (it == has.end()) return otherwise;
        char* end = nullptr;
        const double x = std::strtod(it->second.c_str(), &end);
        if (end == it->second.c_str() || !std::isfinite(x) || x < low || x > high) {
            if (t.error.empty()) t.error = std::string("BAD ") + key;
            return otherwise;
        }
        return x;
    };
    const auto need = [&](const char* key, double low, double high) {
        if (!has.count(key) && t.error.empty()) t.error = std::string("NO ") + key;
        return get(key, 1.0, low, high);
    };
    t.name = has.count("name") ? has["name"].substr(0, 16) : "";
    const std::string kind = has.count("kind") ? has["kind"] : "triode";
    if (kind == "gas") {
        t.model = Gas{get("drop", 8.0, 1.0, 60.0), get("deionise", 75e-6, 1e-6, 1e-3), get("jitter", 0.0015, 0.0, 0.05)};
    } else if (kind == "triode") {
        const double kg = has.count("kg") ? need("kg", 1.0, 1e9) : 0.5 * need("kg1", 1.0, 1e9);
        t.model = ms::Triode{need("mu", 1.0, 500.0), need("ex", 0.8, 4.0), kg, need("kp", 1.0, 5000.0), need("kvb", 0.0, 1e5), get("gridk", 4e-4, 0.0, 0.1)};
    } else if (kind == "pentode") {
        t.model = ms::Pentode{need("mu", 1.0, 500.0), need("ex", 0.8, 4.0), need("kg", 1.0, 1e9), need("kp", 1.0, 5000.0), need("kvb", 0.1, 1e3),
                              get("share", 0.25, 0.0, 0.9), get("gridk", 2e-3, 0.0, 0.1)};
    } else if (kind == "beam") {
        t.model = ms::GatedBeam{need("mu", 1.0, 500.0), need("xs", 0.01, 100.0), need("w", 0.001, 10.0), need("ka", 1e-9, 1.0), need("plate", 0.01, 1.0),
                                need("kvb", 0.1, 1e3), get("gridk", 1e-3, 0.0, 0.1)};
    } else if (kind == "opamp") {
        t.model = OpAmp{need("bandwidth", 1e4, 1e10), need("slew", 1e4, 1e10), get("high", 13.5, 1.0, 15.0), get("low", -13.5, -15.0, -1.0), get("crossover", 0.0, 0.0, 3.0)};
    } else if (kind == "diode") {
        t.model = Diode{need("is", 1e-18, 1e-3), need("n", 0.5, 5.0), get("rs", 1.0, 0.0, 1e4)};
    } else if (kind == "multiplier") {
        t.model = Multiplier{need("signal", 0.001, 100.0), need("carrier", 0.001, 100.0), get("leak.signal", 0.0, 0.0, 1.0), get("leak.carrier", 0.0, 0.0, 1.0)};
    } else if (kind == "transformer") {
        t.model = Transformer{get("low", 0.0, 0.0, 1000.0), get("high", 0.0, 0.0, 1e6), get("full", 1.0, 0.001, 1000.0)};
    } else {
        t.error = "KIND?";
    }
    t.maxVolts = get("max.volts", 300.0, 1.0, 5000.0);
    t.maxWatts = get("max.watts", 1.0, 1e-5, 500.0);
    t.current = get("current", 1e-3, 1e-7, 1.0);
    t.supply = get("supply", std::min(150.0, 0.75 * t.maxVolts), 5.0, 400.0);
    t.screen = get("screen", 0.5 * t.supply, 1.0, 400.0);
    t.emission = get("emission", 30.0 * t.current, 1e-7, 100.0);
    t.heaterVolts = get("heater.volts", 6.3, 0.0, 130.0);
    t.heaterAmps = get("heater.amps", 0.3, 0.0, 20.0);
    t.sections = get("sections", 1.0, 1.0, 4.0);
    t.direct = get("direct", 0.0, 0.0, 1.0) > 0.5;
    if (t.error.empty())
        std::visit([&](const auto& m) { if constexpr (requires { m.tabulate(t.table); }) m.tabulate(t.table); }, t.model);
    return t;
}

}  // namespace valve
