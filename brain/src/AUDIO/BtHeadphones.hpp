#pragma once

#include "MasterTap.hpp"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

/// @file BtHeadphones.hpp
/// @brief The master in a pair of Bluetooth headphones, beside the sound card's outputs.

/// @brief Plays the master in Bluetooth headphones (or a loudspeaker), through BlueALSA.
///
/// The engine keeps the sound card and its clock: a @ref MasterTap hands each block to a thread
/// of this one's, which resamples it (AsrcStream: the headphones run on a clock of their own) and
/// writes it to BlueALSA's PCM. So nothing here can hold the engine up, and headphones that go
/// away take nothing with them. They hear it late, by what Bluetooth takes: see Status::delayMs.
///
/// Pairing is @ref Bluetooth's. The headphones chosen are played to whenever they are connected;
/// they are looked for a few times when chosen and when lost, and connect by themselves later.
class BtHeadphones {
public:
    enum class Phase { off, waiting, playing };
    struct Status {
        Phase phase = Phase::off;
        std::string address, name;
        unsigned rate = 0;       ///< the headphones' sample rate
        float delayMs = 0.0f;    ///< from the engine's block to the ear, as far as they say
        unsigned gaps = 0;       ///< times the sound broke off since they connected
        std::string error;       ///< why they do not play though connected, "" otherwise
    };

    /// @param attach puts a tap on the master (nullptr: takes it off).
    /// @param connect asks Bluetooth to connect an address. Called on this one's thread.
    BtHeadphones(std::function<void(MasterTap*)> attach, std::function<void(const std::string&)> connect);
    ~BtHeadphones();
    BtHeadphones(const BtHeadphones&) = delete;
    BtHeadphones& operator=(const BtHeadphones&) = delete;

    /// @brief Play to @p address from now on, "" to none. Any thread.
    /// @param look go and connect it (false: somebody just did).
    void choose(const std::string& address, const std::string& name, bool look = true);
    /// @brief The user disconnected them: do not go after them. They stay chosen.
    void leave();
    void setLevel(float level01) { level.store(level01, std::memory_order_relaxed); }   ///< any thread
    float levelNow() const { return level.load(std::memory_order_relaxed); }
    Status status() const;
    void stop();

    /// @brief Tests: play to this ALSA PCM instead of BlueALSA's, always there.
    void setPcm(const std::string& name) { pcmName = name; }
    /// @brief Screenshots: headphones that play, without any.
    void demo();

private:
    void run();
    bool play(const std::string& address);   ///< until they go. @return whether they played at all
    bool wanted(const std::string& address) const;

    std::function<void(MasterTap*)> attach;
    std::function<void(const std::string&)> connect;
    MasterTap tap{std::size_t(1) << 15};
    std::string pcmName;
    std::thread thread;
    mutable std::mutex lock;
    std::condition_variable wake;
    Status now;
    int looks = 0;               ///< times left to look for them
    std::atomic<float> level{0.5f};
    std::atomic<bool> stopping{false};
};
