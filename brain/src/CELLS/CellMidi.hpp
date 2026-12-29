#pragma once

#include "CellRack.hpp"

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file CellMidi.hpp
/// @brief The core's MIDI service for cells (CellRack::MidiService): the list of MIDI devices
///        for a cell that wants it, and raw devices streamed as bytes (cell::RawPort).
///
/// A cell names a device on a raw port (part of its name, any case); this opens the first ALSA
/// port whose name holds it and streams every byte: an input's bytes, sysex, clock and active
/// sensing included, go into the port's ring as RtMidi delivers them; an output's ring is read
/// by a thread of this service about every millisecond, cut into whole messages (running status
/// and sysex understood) and sent. The device list is read again every two seconds.

/// @brief Serves every cell that asked for devices: the control thread through @ref serve and @ref forget, and a
///        thread of its own that empties the output ports.
class CellMidi final : public CellRack::MidiService {
public:
    CellMidi();
    ~CellMidi() override;
    CellMidi(const CellMidi&) = delete;
    CellMidi& operator=(const CellMidi&) = delete;

    void serve(CellHost& host, const cell::Descriptor& d) override;
    void forget(CellHost& host) override;

    /// @brief Cuts a byte stream into whole MIDI messages (running status, sysex, realtime
    ///        bytes inside others); @p send gets each. For an output port; also tested alone.
    struct Splitter {
        std::vector<unsigned char> msg;   ///< The message being gathered.
        unsigned char running = 0;   ///< Running status: the last channel message's status byte, 0 for none.
        bool sysex = false;   ///< Inside a sysex, up to its 0xF7.
        /// @brief The next byte of the stream. @p send(bytes, length) is called for each message @p b completes; the bytes
        ///        are valid during the call only.
        template <typename Send> void feed(unsigned char b, Send send);
    };

private:
    struct Port;
    struct Cell;
    void refreshDevices();
    void pump();
    std::mutex lock;   ///< cells, between the control thread and the pump
    std::map<CellHost*, std::unique_ptr<Cell>> cells;
    std::vector<std::string> inputs, outputs;
    std::chrono::steady_clock::time_point listedAt{};
    std::atomic<bool> quit{false};
    std::thread pumpThread;
};

/// @brief The length a status byte's message has (0: sysex or unknown, 1: realtime or tune request).
inline int midiLength(unsigned char status)
{
    if (status < 0x80) return 0;
    if (status < 0xF0) return (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3;
    switch (status) {
    case 0xF1:
    case 0xF3: return 2;
    case 0xF2: return 3;
    case 0xF6: return 1;
    default: return status >= 0xF8 ? 1 : 0;
    }
}

template <typename Send> void CellMidi::Splitter::feed(unsigned char b, Send send)
{
    if (b >= 0xF8) {   // realtime: on its own, wherever it falls
        const unsigned char one[1] = {b};
        send(one, 1);
        return;
    }
    if (b == 0xF0) {
        sysex = true;
        msg.assign(1, b);
        return;
    }
    if (sysex) {
        if (b < 0x80 || b == 0xF7) {
            msg.push_back(b);
            if (b == 0xF7) {
                send(msg.data(), msg.size());
                msg.clear();
                sysex = false;
            }
            return;
        }
        msg.clear();   // a status byte cuts an unfinished sysex: it is dropped
        sysex = false;
    }
    if (b & 0x80) {
        msg.assign(1, b);
        running = b < 0xF0 ? b : 0;   // system common messages cancel running status
    } else {
        if (msg.empty()) {
            if (!running) return;     // a stray data byte
            msg.push_back(running);
        }
        msg.push_back(b);
    }
    const int need = midiLength(msg[0]);
    if (need == 0) {   // a stray EOX or an undefined status: dropped
        msg.clear();
        return;
    }
    if (static_cast<int>(msg.size()) >= need) {
        send(msg.data(), msg.size());
        msg.clear();
    }
}
