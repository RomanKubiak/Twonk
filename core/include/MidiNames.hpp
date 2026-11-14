#pragma once

#include <cctype>
#include <string>

/// @file MidiNames.hpp
/// @brief Comparing MIDI port names in a way that survives a reboot.

/// @brief A port's name without the ALSA client:port numbers RtMidi appends.
///
/// "odyssey synth:odyssey synth MIDI 1 16:0" becomes "odyssey synth:odyssey synth MIDI 1".
/// The numbers follow the order devices were found in, so they change from boot to boot,
/// and a port saved with them would stop matching the next time the order differs.
inline std::string midiPortKey(const std::string& name)
{
    std::size_t end = name.size();
    std::size_t i = end;
    const auto digits = [&](std::size_t& at) {
        const std::size_t from = at;
        while (at > 0 && std::isdigit(static_cast<unsigned char>(name[at - 1]))) --at;
        return at < from;
    };
    if (!digits(i) || i == 0 || name[i - 1] != ':') return name;
    --i;
    if (!digits(i) || i == 0 || name[i - 1] != ' ') return name;
    end = i - 1;
    return name.substr(0, end);
}

/// @brief Whether two port names are the same port, whatever numbers ALSA gave each.
inline bool samePort(const std::string& a, const std::string& b)
{
    return midiPortKey(a) == midiPortKey(b);
}
