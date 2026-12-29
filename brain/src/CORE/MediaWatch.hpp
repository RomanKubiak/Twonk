#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

/// @file MediaWatch.hpp
/// @brief Whether the media folder's drive is there, asked for as long as the app runs.

/// @brief Looks at one folder every second, on a thread of its own: a drive that is failing can
///        hold up whoever asks it anything.
class MediaWatch {
public:
    /// @brief unknown: not looked at yet, or no folder; there: it can be read; gone: it cannot.
    enum class State { unknown, there, gone };

    ~MediaWatch();

    /// @brief The folder to look at; "" = none. The state is unknown until it has been looked at.
    void watch(const std::string& folder);

    /// @brief What was seen last. A drive that is back counts as there once it has stayed for
    ///        @ref settled looks: one with a bad contact comes and goes.
    State state() const { return seen.load(std::memory_order_acquire); }

    /// @brief Whether @p folder can be read now. A folder on a drive that was pulled out still
    ///        looks like one until it is read. May wait for the drive.
    static bool usable(const std::string& folder);

    /// @brief Looks in a row (a second apart) a drive must be there before it counts as back.
    static constexpr int settled = 3;

private:
    void run();

    std::mutex lock;                ///< Guards the three below.
    std::condition_variable wake;
    std::string path;
    bool stopping = false;
    std::atomic<State> seen{State::unknown};
    std::thread worker;
};
