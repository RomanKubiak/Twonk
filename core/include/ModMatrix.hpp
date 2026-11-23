#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

class Parameters;

/// @file ModMatrix.hpp
/// @brief User modulation routes: [source] [amount] [destination].

/// @brief The MOD screen's routes: a parameter or a hardware control drives a parameter
/// or a hardware output.
///
/// Parameter to parameter, control to parameter, and parameter (or control) to control -
/// the NeoSlider's LEDs, the AD/DA hat's DAC. A route is absolute, the way a MIDI-learned
/// knob is: the destination follows the source, scaled by the amount; a negative amount
/// turns it upside down. A destination is written only when its source moves, so a
/// joystick at rest does not hold a parameter still and the screen can still change it.
///
/// Sources and destinations are named by stable keys ("param:track.0.level",
/// "ctl:joy.a1"), which is what sessions store.
class ModMatrix {
public:
    static constexpr int maxRoutes = 32;   ///< Routes a session can hold.

    /// @brief One route.
    struct Route {
        std::string source;        ///< key of what drives it, "" = off
        float amount = 1.0f;       ///< -1..1
        std::string destination;   ///< key of what it drives, "" = off
        float lastSource = -1.0f;  ///< source value at the last write, to write only on a move
        float output = 0.0f;       ///< the value it last produced, 0..1, for the screen
    };

    /// @brief The hardware controls' readings, 0..1, as the probe last saw them.
    struct ControlInputs {
        bool neoSlider = false;  float neo = 0.0f;
        bool joystick = false;   std::array<float, 4> ads{};   ///< ADS1115 A0..A3
        bool hat = false;        std::array<float, 8> hatIn{}; ///< ADS1256 AD0..AD7
    };

    /// @brief What the routes want the hardware outputs to be, 0..1; each set only if a route drives it.
    struct ControlOutputs {
        std::array<float, 3> led{};    std::array<bool, 3> ledSet{};   ///< NeoSlider LEDs R, G, B
        std::array<float, 2> dac{};    std::array<bool, 2> dacSet{};   ///< DAC8532 A, B
    };

    /// @brief One entry of a source or destination list.
    struct Endpoint {
        std::string key;    ///< what is stored
        std::string label;  ///< what is shown
    };

    std::vector<Route>& routes() { return list; }
    const std::vector<Route>& routes() const { return list; }
    bool add();                    ///< @brief Append an empty route. @return false when full.
    void remove(int index);        ///< @brief Delete route @p index.
    void clear() { list.clear(); }

    /// @brief Whether any route reads or drives a hardware control (so the probe must run).
    bool usesControls() const;
    /// @brief Whether any route reads or drives the AD/DA hat (its inputs or its DAC).
    bool usesHat() const;

    /// @brief Everything a route can read: the controls first, then every parameter but the
    ///        effects' (inserts, EQ and compressor strips, send buses), which make poor sources.
    static std::vector<Endpoint> sources(const Parameters& params);
    /// @brief Everything a route can drive: the controls' outputs first, then every parameter.
    static std::vector<Endpoint> destinations(const Parameters& params);

    /// @brief Destinations that are not parameters - the Odyssey board's, which live in its
    ///        patches - and how a route writes one (its key, a value 0..1). Keys start "oddy:".
    static void setExternal(std::vector<Endpoint> destinations, std::function<void(const std::string&, float)> writer);

    /// @brief Run the routes once (the frame loop).
    /// @param params   read as sources, written as destinations
    /// @param inputs   the controls' readings
    /// @param outputs  filled with what the routes want the hardware outputs to be
    void evaluate(Parameters& params, const ControlInputs& inputs, ControlOutputs& outputs);

    /// @brief The routes as session records, one "mod" line each.
    std::string capture() const;
    /// @brief Take one session record's fields (after "mod"); ignores what it cannot read.
    void applyRecord(const std::string& fields);

private:
    std::vector<Route> list;
};
