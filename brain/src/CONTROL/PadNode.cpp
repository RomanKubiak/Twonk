#include "PadNode.hpp"

#include <algorithm>
#include <cmath>

/// @file PadNode.cpp
/// @brief A controller's axes and buttons, named and scaled to 0..1.

namespace {
bool padKey(int code)   // what a game controller's drivers use
{
    return (code >= BTN_MISC && code < BTN_DIGI && !(code >= BTN_MOUSE && code <= BTN_TASK)) || code == BTN_TOUCH ||
           (code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT) || (code >= BTN_TRIGGER_HAPPY && code <= BTN_TRIGGER_HAPPY40);
}
}  // namespace

bool PadNode::usable(const PadCaps& c)
{
    if (c.name.find("(AVRCP)") != std::string::npos) return false;   // a headset's or a phone's play keys
    const auto has = [&](int k) { return std::find(c.keys.begin(), c.keys.end(), k) != c.keys.end(); };
    if (std::any_of(c.keys.begin(), c.keys.end(), padKey) || !c.axes.empty() || !c.wheels.empty()) return true;
    return !c.keys.empty() && !(has(KEY_Q) && has(KEY_SPACE) && has(KEY_LEFTSHIFT));   // a remote, not a keyboard
}

std::size_t PadNode::add(std::string key, std::string label, bool button)
{
    list.push_back({std::move(key), std::move(label), 0.0f, button});
    return list.size() - 1;
}

PadNode::PadNode(const PadCaps& c) : caps(c)
{
    gamepad = std::any_of(caps.keys.begin(), caps.keys.end(), [](int k) { return k >= BTN_JOYSTICK && k < BTN_DIGI; });
    const auto axis = [&](int code) { return std::any_of(caps.axes.begin(), caps.axes.end(), [&](const auto& a) { return a.first == code; }); };
    // the kernel's own drivers have the right stick on RX RY and the triggers on Z RZ; a pad read by
    // its HID descriptor alone has the right stick on Z RZ and the triggers on GAS and BRAKE
    const bool named = axis(ABS_RX) || axis(ABS_RY);
    for (const auto& [code, info] : caps.axes) {
        Axis a;
        a.info = info;
        a.centred = true;
        std::string key, label;
        if (caps.motion) {
            static const char* const names[6][2] = {{"tilt.x", "TILT X"}, {"tilt.y", "TILT Y"}, {"tilt.z", "TILT Z"}, {"turn.x", "TURN X"}, {"turn.y", "TURN Y"}, {"turn.z", "TURN Z"}};
            if (code > ABS_RZ) continue;
            key = names[code][0], label = names[code][1];
        } else {
            switch (code) {
            case ABS_X: key = "x", label = gamepad ? "LEFT STICK X" : "X"; break;
            case ABS_Y: key = "y", label = gamepad ? "LEFT STICK Y" : "Y", a.flipped = true; break;
            case ABS_RX: key = "rx", label = "RIGHT STICK X"; break;
            case ABS_RY: key = "ry", label = "RIGHT STICK Y", a.flipped = true; break;
            case ABS_Z: key = "z", label = named ? "LEFT TRIGGER" : "RIGHT STICK X", a.centred = !named; break;
            case ABS_RZ: key = "rz", label = named ? "RIGHT TRIGGER" : "RIGHT STICK Y", a.centred = a.flipped = !named; break;
            case ABS_THROTTLE: key = "throttle", label = "THROTTLE", a.centred = false; break;
            case ABS_RUDDER: key = "rudder", label = "RUDDER"; break;
            case ABS_WHEEL: key = "wheel", label = "WHEEL"; break;
            case ABS_GAS: key = "gas", label = "RIGHT TRIGGER", a.centred = false; break;
            case ABS_BRAKE: key = "brake", label = "LEFT TRIGGER", a.centred = false; break;
            case ABS_HAT0X: key = "hat.x", label = "PAD X"; break;
            case ABS_HAT0Y: key = "hat.y", label = "PAD Y", a.flipped = true; break;
            default:
                if (code >= ABS_MISC) continue;   // the touch points of a pad: X and Y already say where
                key = "abs." + std::to_string(code), label = "AXIS " + std::to_string(code), a.centred = false;
            }
        }
        a.at = add(key, label, false);
        list[a.at].value = a.smooth = axisValue(a, info.value);
        axes[code] = a;
    }
    for (const int code : caps.wheels) {   // a pad sending like a mouse: where it has been moved to
        const std::string n = code == REL_X ? "X" : code == REL_Y ? "Y" : code == REL_WHEEL ? "WHEEL" : "";
        if (n.empty()) continue;
        wheels[code] = add(code == REL_X ? "move.x" : code == REL_Y ? "move.y" : "move.wheel", "MOVE " + n, false);
        list[wheels[code]].value = 0.5f;
    }
    for (const int code : caps.keys)
        if (padKey(code)) keys[code] = add("btn." + std::to_string(code), keyLabel(code), true);
}

std::string PadNode::keyLabel(int code) const
{
    const bool sony = caps.vendor == 0x054c;
    switch (code) {
    case BTN_SOUTH: return sony ? "CROSS" : "A";
    case BTN_EAST: return sony ? "CIRCLE" : "B";
    case BTN_NORTH: return sony ? "TRIANGLE" : "X";   // (the kernel's BTN_X and BTN_Y)
    case BTN_WEST: return sony ? "SQUARE" : "Y";
    case BTN_C: return "C";
    case BTN_Z: return "Z";
    case BTN_TL: return "L1";
    case BTN_TR: return "R1";
    case BTN_TL2: return "L2";
    case BTN_TR2: return "R2";
    case BTN_SELECT: return "SELECT";
    case BTN_START: return "START";
    case BTN_MODE: return "HOME";
    case BTN_THUMBL: return "L3";
    case BTN_THUMBR: return "R3";
    case BTN_TOUCH: return "TOUCHED";
    case BTN_DPAD_UP: return "UP";
    case BTN_DPAD_DOWN: return "DOWN";
    case BTN_DPAD_LEFT: return "LEFT";
    case BTN_DPAD_RIGHT: return "RIGHT";
    case BTN_LEFT: return "MOUSE 1";
    case BTN_RIGHT: return "MOUSE 2";
    case BTN_MIDDLE: return "MOUSE 3";
    case KEY_VOLUMEUP: return "VOLUME UP";
    case KEY_VOLUMEDOWN: return "VOLUME DOWN";
    case KEY_PLAYPAUSE: return "PLAY";
    case KEY_NEXTSONG: return "NEXT";
    case KEY_PREVIOUSSONG: return "PREVIOUS";
    case KEY_ENTER: return "ENTER";
    case KEY_BACK: return "BACK";
    case KEY_HOMEPAGE: return "HOME";
    case KEY_UP: return "KEY UP";
    case KEY_DOWN: return "KEY DOWN";
    case KEY_LEFT: return "KEY LEFT";
    case KEY_RIGHT: return "KEY RIGHT";
    default: break;
    }
    if (code >= BTN_JOYSTICK && code < BTN_GAMEPAD) return "BUTTON " + std::to_string(code - BTN_JOYSTICK + 1);
    if (code >= BTN_TRIGGER_HAPPY && code <= BTN_TRIGGER_HAPPY40) return "EXTRA " + std::to_string(code - BTN_TRIGGER_HAPPY + 1);
    if (code >= BTN_MISC && code < BTN_MOUSE) return "BUTTON " + std::to_string(code - BTN_MISC + 1);
    return "KEY " + std::to_string(code);
}

float PadNode::axisValue(const Axis& a, int raw) const
{
    const float lo = static_cast<float>(a.info.minimum), hi = static_cast<float>(a.info.maximum);
    if (hi <= lo) return a.centred ? 0.5f : 0.0f;
    if (caps.motion && a.info.resolution > 0) {   // units per g, or per degree a second: one g, or a turn a second, is the end
        const bool turn = a.at < list.size() && list[a.at].key.rfind("turn", 0) == 0;
        const float full = static_cast<float>(a.info.resolution) * (turn ? 360.0f : 1.0f);
        return std::clamp(0.5f + 0.5f * static_cast<float>(raw) / full, 0.0f, 1.0f);
    }
    if (!a.centred) return std::clamp((static_cast<float>(raw) - lo) / (hi - lo), 0.0f, 1.0f);
    const float half = (hi - lo) * 0.5f;
    float d = (static_cast<float>(raw) - (lo + half)) / half;
    if (a.flipped) d = -d;
    // the dead zone, taken out of the way and not cut off; a D-pad (-1, 0, 1) has none
    const float dead = half > 2.0f ? std::max(0.06f, static_cast<float>(a.info.flat) / half) : 0.0f;
    d = std::fabs(d) <= dead ? 0.0f : std::copysign((std::fabs(d) - dead) / (1.0f - dead), d);
    return std::clamp(0.5f + 0.5f * d, 0.0f, 1.0f);
}

bool PadNode::event(int type, int code, int value)
{
    if (type == EV_ABS) {
        const auto it = axes.find(code);
        if (it == axes.end()) return false;
        Axis& a = it->second;
        const float v = axisValue(a, value);
        if (!caps.motion) {
            list[a.at].value = v;
            return false;
        }
        a.smooth += (v - a.smooth) * 0.15f;
        if (std::fabs(a.smooth - list[a.at].value) > 0.006f) list[a.at].value = a.smooth;   // not its noise
        return false;
    }
    if (type == EV_REL) {
        const auto it = wheels.find(code);
        if (it == wheels.end()) return false;
        float& v = list[it->second].value;
        v = std::clamp(v + static_cast<float>(value) * (code == REL_WHEEL ? 0.05f : code == REL_Y ? -0.001f : 0.001f), 0.0f, 1.0f);
        return false;
    }
    if (type != EV_KEY || value == 2) return false;
    auto it = keys.find(code);
    const bool fresh = it == keys.end();
    if (fresh) {
        if (value == 0) return false;
        it = keys.emplace(code, add("btn." + std::to_string(code), keyLabel(code), true)).first;
    }
    list[it->second].value = value ? 1.0f : 0.0f;
    return fresh;
}
