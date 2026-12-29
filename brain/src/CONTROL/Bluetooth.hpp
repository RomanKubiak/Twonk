#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file Bluetooth.hpp
/// @brief Finding, pairing and connecting Bluetooth devices, through the system's BlueZ.

/// @brief BlueZ over D-Bus, on a thread of its own: everything here returns at once and the state
///        shows what became of it.
///
/// It is for the controllers (@ref BtPads reads them once connected) and for headphones
/// (@ref BtHeadphones plays to them). BLE MIDI is the
/// twonk-blemidi service's, which this leaves alone: the agent here answers only for the device
/// being paired from here.
class Bluetooth {
public:
    /// @brief A device BlueZ knows of.
    struct Device {
        std::string path;      ///< BlueZ's object
        std::string address;   ///< "00:11:22:33:44:55", what every call here takes
        std::string name;      ///< "" when it has not said
        int rssi = 0;          ///< dBm while it is being heard, else 0
        /// @brief BlueZ keeps its key.
        bool paired = false, connected = false;   ///< it is on the air with us now
        bool controller = false;   ///< says it is a game controller, or reads like one
        bool headphones = false;   ///< plays sound: headphones, a headset, a loudspeaker
    };
    /// @brief All the screen shows of it.
    struct State {
        bool ready = false;        ///< there is a Bluetooth adapter and BlueZ answers
        bool scanning = false;   ///< looking for devices now
        std::string busy;          ///< the address something is being done to
        std::string message;       ///< what that is, or how the last one went
        bool failed = false;       ///< the message is of a failure
        std::vector<Device> devices;   ///< connected first, then paired, then by how near
    };

    ~Bluetooth();
    /// @brief Keep the state fresh: called every frame while a page shows it. Starts the thread.
    void want();
    /// @brief A copy of the state as last read (once a second while @ref want is called). Any thread.
    State state() const;

    /// @brief Called on the thread here with headphones just paired or connected from here. Set it
    ///        before anything else is asked.
    std::function<void(const Device&)> onHeadphones;

    void scan(bool on);                         ///< @brief Look for devices, for up to a minute.
    void pair(const std::string& address);      ///< @brief Pair, trust (it may reconnect by itself) and connect.
    /// @brief Connect a paired device. Like all of these it returns at once; nothing is asked while another
    ///        device is being seen to (State::busy).
    void connect(const std::string& address);
    void disconnect(const std::string& address);   ///< Let it go; the pairing stays.
    void forget(const std::string& address);    ///< @brief Remove the pairing.
    /// @brief End the thread, waiting for what it is doing. Called by the owner before it goes.
    void stop();

    /// @brief What to say to a BlueZ error ("org.bluez.Error.AuthenticationFailed").
    static std::string explain(const std::string& error, const std::string& text);
    /// @brief Whether a device is a controller, by what it says of itself.
    static bool looksLikeController(const std::string& icon, unsigned deviceClass, unsigned appearance, const std::string& name);
    /// @brief Whether a device plays sound, by what it says of itself; @p sink: it lists the A2DP sink service.
    static bool looksLikeHeadphones(const std::string& icon, unsigned deviceClass, bool sink);

private:
    struct Impl;
    enum class Do { scanOn, scanOff, pair, connect, disconnect, forget };
    void ask(Do what, const std::string& address = std::string());
    void run();
    void start();   ///< the thread, if it is not running; the lock held

    std::thread thread;
    mutable std::mutex lock;
    std::condition_variable wake;
    std::deque<std::pair<Do, std::string>> asked;
    State now;
    std::chrono::steady_clock::time_point wantedUntil{};
    std::atomic<bool> stopping{false};
};
