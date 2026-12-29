#include "StallWatch.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <thread>

#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#include <pthread.h>
#include <unistd.h>

/// @file StallWatch.cpp
/// @brief The signal handlers and the watchdog thread.

namespace stallwatch {

namespace {

std::atomic<std::uint64_t> frames{0};
pthread_t uiThread{};
bool installed = false;

/// @brief Write @p text with write(2): the one thing safe in a signal handler.
void say(const char* text) { [[maybe_unused]] const ssize_t n = ::write(STDERR_FILENO, text, std::strlen(text)); }

void stack()
{
#if defined(__GLIBC__)
    void* frames[64];
    const int n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, STDERR_FILENO);
#else
    say("  (no backtrace on this libc)\n");
#endif
}

void onCrash(int sig)
{
    say("\n*** twonk: fatal signal ");
    say(sig == SIGSEGV ? "SIGSEGV" : sig == SIGBUS ? "SIGBUS" : sig == SIGFPE ? "SIGFPE" : sig == SIGILL ? "SIGILL" : "SIGABRT");
    say(pthread_equal(pthread_self(), uiThread) ? " in the UI thread\n" : " in another thread\n");
    stack();
    say("*** end of stack\n");
    std::signal(sig, SIG_DFL);   // and die as it would have, a core included where allowed
    std::raise(sig);
}

void onStallProbe(int)
{
    say("\n*** twonk: the UI thread has stalled; it is here:\n");
    stack();
    say("*** end of stack\n");
}

}  // namespace

void install()
{
    uiThread = pthread_self();
    struct sigaction crash{};
    crash.sa_handler = onCrash;
    sigemptyset(&crash.sa_mask);
    crash.sa_flags = SA_RESETHAND | SA_ONSTACK;
    for (int sig : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT})
        sigaction(sig, &crash, nullptr);
    struct sigaction probe{};
    probe.sa_handler = onStallProbe;
    sigemptyset(&probe.sa_mask);
    probe.sa_flags = SA_RESTART;   // the stalled call carries on afterwards
    sigaction(SIGUSR2, &probe, nullptr);
    // the backtrace machinery loads on first use: load it now, not in a crash
#if defined(__GLIBC__)
    void* warm[1];
    backtrace(warm, 1);
#endif
    installed = true;
}

void beat() { frames.fetch_add(1, std::memory_order_relaxed); }

void start(double seconds)
{
    if (!installed)
        return;
    std::thread([seconds] {
        using clock = std::chrono::steady_clock;
        std::uint64_t seen = frames.load(std::memory_order_relaxed);
        auto since = clock::now();
        auto reported = clock::time_point{};
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const std::uint64_t now = frames.load(std::memory_order_relaxed);
            if (now != seen) {
                if (reported != clock::time_point{}) {
                    std::fprintf(stderr, "*** twonk: the UI thread is moving again after %.1f s\n",
                                 std::chrono::duration<double>(clock::now() - since).count());
                    reported = {};
                }
                seen = now;
                since = clock::now();
                continue;
            }
            const auto t = clock::now();
            if (t - since > std::chrono::duration<double>(seconds) &&
                (reported == clock::time_point{} || t - reported > std::chrono::seconds(30))) {
                std::fprintf(stderr, "*** twonk: no UI frame for %.1f s\n", std::chrono::duration<double>(t - since).count());
                pthread_kill(uiThread, SIGUSR2);
                reported = t;
            }
        }
    }).detach();
}

}  // namespace stallwatch
