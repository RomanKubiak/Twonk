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

/// @brief Whether @p lowered (a port or card name in lower case) names one of Twonk's own: the
///        core's ports ("twonk in", "twonk notes", ...) or a board on Twonk firmware ("twonk mixer").
///        Boards flashed before the project was renamed still say "groovecan", so that counts too.
inline bool isOwnName(const std::string& lowered)
{
    return lowered.find("twonk") != std::string::npos || lowered.find("groovecan") != std::string::npos;
}

/// @brief Whether @p name starts with Twonk's name (or the old one, see @ref isOwnName).
inline bool startsWithOwnName(const std::string& name)
{
    return name.rfind("twonk", 0) == 0 || name.rfind("groovecan", 0) == 0;
}

/// @brief Whether @p name is a MIDI port of the Teensy running the Evolver instances: "Evolver:Evolver 1"
///        and "Evolver:Evolver 2" as its firmware names them, or "Teensy MIDIx4:Teensy MIDIx4 MIDI n"
///        from a board still on the older firmware. Never one of the core's own ports or the
///        mixer's (theirs say "twonk").
inline bool isEvolverBoardPort(const std::string& name)
{
    std::string l;
    for (char c : name) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (isOwnName(l)) return false;
    return l.rfind("evolver:", 0) == 0 || l.find("teensy") != std::string::npos;
}
