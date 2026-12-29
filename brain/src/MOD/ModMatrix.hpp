#pragma once

#include <array>
#include <functional>
#include <string>
#include <vector>

class Parameter;
class Parameters;

/// @file ModMatrix.hpp
/// @brief User modulation routes: [source] [amount] [destination].

/// @brief The MOD screen's routes: a source - an LFO, an envelope, a hardware control, a
/// clock, audio or sequencer signal - drives a parameter or a hardware output.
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
        /// @brief The NeoSlider answers.
        bool neoSlider = false;  float neo = 0.0f;   ///< where it is, 0..1
        /// @brief The ADS1115 with the joystick is there, and its inputs.
        bool joystick = false;   std::array<float, 4> ads{};   ///< ADS1115 A0..A3
        /// @brief The AD/DA hat is there, and its inputs.
        bool hat = false;        std::array<float, 8> hatIn{}; ///< ADS1256 AD0..AD7
    };

    /// @brief What the routes want the hardware outputs to be, 0..1; each set only if a route drives it.
    struct ControlOutputs {
        /// @brief The LEDs' levels, and which of them a route drives.
        std::array<float, 3> led{};    std::array<bool, 3> ledSet{};   ///< NeoSlider LEDs R, G, B
        /// @brief The DAC's outputs, and which of them a route drives.
        std::array<float, 2> dac{};    std::array<bool, 2> dacSet{};   ///< DAC8532 A, B
    };

    /// @brief One entry of a source or destination list.
    struct Endpoint {
        std::string key;    ///< what is stored
        std::string label;  ///< what is shown
    };

    /// @brief The routes, in the order of the screen's rows. UI thread.
    std::vector<Route>& routes() { return list; }
    /// @brief The routes, to read. UI thread.
    const std::vector<Route>& routes() const { return list; }
    bool add();                    ///< @brief Append an empty route. @return false when full.
    void remove(int index);        ///< @brief Delete route @p index.
    void clear() { list.clear(); }   ///< No routes at all.

    /// @brief Whether any route reads or drives a hardware control (so the probe must run).
    bool usesControls() const;
    /// @brief Whether any route reads or drives the AD/DA hat (its inputs or its DAC).
    bool usesHat() const;

    /// @brief Everything a route can read: what makes a value of its own - the controls, the
    ///        signals (`setSignals`: the core's LFOs and envelopes, clock, audio, sequencer),
    ///        and the parameters that are outputs (a 1601's). A parameter that is a setting -
    ///        a synth's cutoff, an LFO's shape - is a destination only.
    static std::vector<Endpoint> sources(const Parameters& params);
    /// @brief Whether parameter @p id is one a route reads: an output, not a setting.
    static bool isSourceParam(const std::string& id);

    /// @brief Sources that are not parameters - the LFOs' and envelopes' outputs, the clock,
    ///        audio and sequencer signals - and how a route reads one (its key; 0..1, or
    ///        negative when it is not there). Keys start "sig:".
    static void setSignals(std::vector<Endpoint> sources, std::function<float(const std::string&)> reader);
    static float readSignal(const std::string& key);   ///< @brief What signal @p key gives now, 0..1; negative when it is not there.
    /// @brief How often @ref setSignals was called: the list may have changed when this has.
    static int signalsSet();
    /// @brief Everything a route can drive: the controls' outputs first, then every parameter.
    static std::vector<Endpoint> destinations(const Parameters& params);

    /// @brief Whether a route can drive @p param: any but the outputs of the sequencers and the pad.
    static bool isTargetParam(const Parameter& param);
    /// @brief The hardware controls a route can read, and the outputs it can drive, whether connected or not.
    static const std::vector<Endpoint>& controlSources();
    /// @brief The outputs, as above.
    static const std::vector<Endpoint>& controlDestinations();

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
