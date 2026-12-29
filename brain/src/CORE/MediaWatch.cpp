#include "MediaWatch.hpp"

#include <dirent.h>

#include <cerrno>
#include <chrono>

/// @file MediaWatch.cpp
/// @brief The look at the media folder, once a second.

MediaWatch::~MediaWatch()
{
    {
        std::lock_guard<std::mutex> guard(lock);
        stopping = true;
    }
    wake.notify_one();
    if (worker.joinable()) worker.join();
}

void MediaWatch::watch(const std::string& folder)
{
    {
        std::lock_guard<std::mutex> guard(lock);
        if (folder == path) return;
        path = folder;
        seen.store(State::unknown, std::memory_order_release);
    }
    if (!folder.empty() && !worker.joinable()) worker = std::thread(&MediaWatch::run, this);
    wake.notify_one();
}

bool MediaWatch::usable(const std::string& folder)
{
    DIR* dir = ::opendir(folder.c_str());
    if (!dir) return false;
    errno = 0;
    while (::readdir(dir)) {}   // every entry: the error comes with the first one that has to be read
    const bool ok = errno == 0;
    ::closedir(dir);
    return ok;
}

void MediaWatch::run()
{
    std::unique_lock<std::mutex> guard(lock);
    std::string last;
    int good = 0;
    while (!stopping) {
        const std::string now = path;
        if (now != last) good = 0;
        const bool first = now != last;
        last = now;
        if (!now.empty()) {
            guard.unlock();
            const bool ok = usable(now);
            guard.lock();
            if (now != path) continue;   // another folder meanwhile: look at that one
            good = ok ? good + 1 : 0;
            if (!ok) seen.store(State::gone, std::memory_order_release);
            else if (first || good >= settled) seen.store(State::there, std::memory_order_release);
        }
        if (!stopping) wake.wait_for(guard, std::chrono::seconds(1), [&] { return stopping || path != last; });
    }
}
