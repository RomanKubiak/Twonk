#pragma once

#include "PadNode.hpp"

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/// @file BtPads.hpp
/// @brief The game controllers connected over Bluetooth, read as they are played.

/// @brief Finds the kernel's input nodes that came over Bluetooth and reads them on a thread of its
///        own: they come and go with the connection. Pairing is @ref Bluetooth's.
///
/// One controller is often several nodes (buttons and sticks, motion sensors, a touchpad): they are
/// put together by its address.
class BtPads {
public:
    /// @brief One stick axis, button, trigger or sensor.
    struct Control {
        std::string key;      ///< for the mod sources: "pad.wireless-controller.x"
        std::string label;    ///< "LEFT STICK X"
        float value = 0.0f;   ///< 0..1; what springs back rests at 0.5, a button is 0 or 1
        bool button = false;   ///< a button: only ever 0 or 1
    };
    /// @brief A controller: all its nodes together.
    struct Device {
        std::string name;     ///< "Wireless Controller"
        std::string address;   ///< its Bluetooth address
        std::vector<Control> controls;   ///< of all its nodes, one after the other
    };

    ~BtPads();
    /// @brief Start the thread that looks for them; again while it runs does nothing.
    void start();
    /// @brief Join the thread and close the nodes. The list is empty afterwards.
    void stop();

    /// @brief The controllers and where their controls are now.
    /// @param[in,out] list    Filled anew when @p version is not the current one, else only its values.
    /// @param[in,out] version 0 for a first call.
    /// @return Whether the list itself changed: a controller came or went, or showed a new button.
    bool read(std::vector<Device>& list, std::uint64_t& version) const;

    /// @brief A name as part of a key: "Joy-Con (L)" is "joy-con-l".
    static std::string slug(const std::string& name);

private:
    struct Node {
        int fd = -1;
        std::string file;
        std::string key;      ///< "pad.<slug>." what its controls' keys start with
        PadNode pad;
    };
    void run();
    void look();                                   ///< @brief New nodes in /dev/input.
    static bool capabilities(int fd, PadCaps& out);
    void refresh(Node& n);                         ///< @brief After events were lost: where everything is.
    void rebuild();                                ///< @brief @ref shown from the nodes; the lock held.
    std::string keyFor(const PadCaps& caps);

    std::thread thread;
    std::atomic<bool> running{false};
    std::vector<std::unique_ptr<Node>> nodes;      ///< the thread's
    std::map<std::string, std::uint64_t> passed;   ///< nodes that are not a Bluetooth controller's, by inode and change time
    std::map<std::string, std::vector<std::string>> numbers;   ///< the addresses that had a name, in order

    mutable std::mutex lock;
    std::vector<Device> shown;
    std::vector<std::pair<const Node*, std::size_t>> from;   ///< each of shown's controls in turn: the node's and which
    std::uint64_t changed = 1;
};
