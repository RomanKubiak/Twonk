#pragma once

#include <cstdint>
#include <linux/input.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

/// @file PadNode.hpp
/// @brief One of a controller's input nodes: what it can do, and where its controls are.

/// @brief What the kernel says a node can do (the EVIOCG* calls' answers).
struct PadCaps {
    std::string name;                              ///< "Wireless Controller Motion Sensors"
    std::string address;                           ///< the Bluetooth address (EVIOCGUNIQ), may be ""
    int vendor = 0;
    bool motion = false;                           ///< INPUT_PROP_ACCELEROMETER: accelerometer and gyroscope
    std::vector<int> keys;                         ///< EV_KEY codes
    std::vector<int> wheels;                       ///< EV_REL codes
    std::vector<std::pair<int, input_absinfo>> axes;   ///< EV_ABS codes and their ranges
};

/// @brief A node's controls as values from 0 to 1: a stick rests at 0.5 with up and right towards 1,
///        a trigger goes from 0, a button is 0 or 1, a motion sensor is 0.5 level or still.
///
/// Sticks have a small dead zone round the middle and motion is smoothed, so a controller lying on
/// the table sends nothing and what it modulates stays where the screen puts it. Buttons a game
/// controller has are listed from the start; anything else (a remote that claims every key there
/// is) once it has been pressed.
class PadNode {
public:
    struct Control {
        std::string key;      ///< "x", "btn.304": the same for every controller of a make
        std::string label;    ///< "LEFT STICK X"
        float value = 0.0f;
        bool button = false;
    };

    explicit PadNode(const PadCaps& caps);

    /// @brief Whether a node is a controller's: not a headset's buttons and not a keyboard.
    static bool usable(const PadCaps& caps);
    /// @brief Whether the screen should not get it too: a game controller's own nodes (its touchpad
    ///        would move the pointer), not a mouse or a remote.
    bool ours() const { return gamepad || caps.motion || caps.name.find("Touchpad") != std::string::npos; }

    /// @brief An event as read from the node. @return whether a control was added to the list.
    bool event(int type, int code, int value);
    const std::vector<Control>& controls() const { return list; }
    const PadCaps& about() const { return caps; }

private:
    struct Axis {
        input_absinfo info{};
        std::size_t at = 0;
        bool centred = false, flipped = false;
        float smooth = 0.5f;
    };
    std::size_t add(std::string key, std::string label, bool button);
    std::string keyLabel(int code) const;
    float axisValue(const Axis& a, int raw) const;

    PadCaps caps;
    bool gamepad = false;
    std::vector<Control> list;
    std::map<int, Axis> axes;
    std::map<int, std::size_t> keys, wheels;
};
