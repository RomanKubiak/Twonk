#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/// @file MidiMonitor.hpp
/// @brief CONFIG > MIDI's monitor: every MIDI input's messages as text.

/// @brief Turns MIDI messages into readable lines: the type, the hex, and what is known in
///        decimal (channel 1-16, note and its name, controller and its name, value). Keeps the
///        NRPN / RPN state of each source and channel: once a parameter's number (99/98 or
///        101/100) and its value (6 and 38) have all come in, one more line gives the number and
///        the 14-bit value. Pure: the monitor feeds it, and so do the tests.
class MidiDecoder {
public:
    /// @brief One message from @p source: a line for it, and a second one when it completed an
    ///        (N)RPN. Each line is "TYPE  hex  details" (no time and no source: the monitor adds them).
    std::vector<std::string> feed(const std::string& source, const unsigned char* bytes, std::size_t count);

    static std::string noteName(int note);         ///< @brief 60 -> "C4"
    static const char* controllerName(int number); ///< @brief 7 -> "Volume", "" when it has no name
    /// @brief "90 3C 64", the first @p max bytes; " .." after them when there are more.
    static std::string hex(const unsigned char* bytes, std::size_t count, std::size_t max = 12);

private:
    struct Param {
        int msb = -1, lsb = -1;       ///< the selected parameter (-1: not yet)
        int dataMsb = -1, dataLsb = -1;
        bool rpn = false;             ///< the selection came by 101/100
    };
    std::map<std::pair<std::string, int>, Param> params;   ///< by source and channel
};

/// @brief Listens to every MIDI input there is (the core's own left out) and keeps the last few
///        hundred messages as lines for CONFIG > MIDI. Opened the first time the tab is shown;
///        ALSA is kept out of this header.
class MidiMonitor {
public:
    /// @brief One line of the list.
    struct Line {
        /// @brief When ("14:03:07.120", local time), the port's name, and what it was.
        std::string time, source, text;
        int kind = 0;   ///< 0 a message, 1 a decoded (N)RPN, 2 SysEx / system, 3 plugged in, 4 unplugged
    };
    static constexpr std::size_t maxLines = 400;   ///< lines kept; the oldest goes for a new one

    MidiMonitor();
    ~MidiMonitor();
    MidiMonitor(const MidiMonitor&) = delete;
    MidiMonitor& operator=(const MidiMonitor&) = delete;

    /// @brief Open the inputs that came, close the ones that went. UI thread, while shown
    ///        (it looks again every two seconds by itself).
    void poll(double now);
    /// @brief The port @p alsaName was plugged in or out: @p text goes into the lines (shown or not,
    ///        so what happened meanwhile is there when the tab is opened), and the ports are looked
    ///        at again on the next @ref poll. UI thread.
    void portChanged(const std::string& alsaName, bool plugged, const std::string& text);
    /// @brief The lines, oldest first, and a count that grows with every line added.
    std::vector<Line> lines(std::uint64_t* added = nullptr) const;
    /// @brief Empty the list. UI thread.
    void clear();
    bool paused = false;          ///< nothing is added while set
    bool showClock = false;       ///< MIDI clock and active sensing (24 a beat: off by default)
    bool showStatus = false;      ///< the odyssey board's heartbeat (CC 20-29 on channel 16, 10 a second: off by default)

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
