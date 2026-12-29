#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/// @file SeqInputs.hpp
/// @brief Many MIDI inputs on one ALSA client.

/// @brief Listens to any number of MIDI inputs, each message handed over with the port it came from.
///
/// RtMidi makes an ALSA client for every port it opens, and the sequencer has room for 64 programs'
/// clients in all: listening to every device a few times over used them up. Here one client and one
/// thread take all of them. ALSA is kept out of this header.
class SeqInputs {
public:
    /// @brief One whole message (SysEx put together again). Called on the listening thread.
    using Handler = std::function<void(const std::string& port, const unsigned char* bytes, std::size_t count,
                                       std::chrono::steady_clock::time_point at)>;

    /// @brief Listens to nothing until told which ports.
    /// @param handler given every message.
    /// @param clientName as other programs see it (the core's own begin with "twonk").
    /// @param realtime the thread runs with the MIDI threads' priority: for a clock.
    SeqInputs(std::string clientName, Handler handler, bool realtime = false);
    ~SeqInputs();
    SeqInputs(const SeqInputs&) = delete;
    SeqInputs& operator=(const SeqInputs&) = delete;

    /// @brief The inputs there are, as RtMidi names them ("MiniBrute:MiniBrute 36:0"). One thread
    ///        calls this and the ones below.
    std::vector<std::string> list();
    /// @brief Listen to exactly these (names as @ref list gives them).
    void set(const std::vector<std::string>& ports);
    /// @brief @p port was unplugged (ALSA dropped it): it may come back under the same name.
    void forget(const std::string& port);
    const std::vector<std::string>& open() const;   ///< @brief The ones listened to.

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
