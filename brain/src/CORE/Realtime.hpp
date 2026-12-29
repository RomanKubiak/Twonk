#pragma once

#include <cerrno>
#include <cstdio>
#include <cstring>

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>

/// @file Realtime.hpp
/// @brief Realtime scheduling for the threads that keep time.
///
/// On the PREEMPT_RT kernel a SCHED_FIFO thread runs as soon as it is woken, ahead of the UI
/// and everything else. The service grants the right (LimitRTPRIO, LimitMEMLOCK); without it
/// the calls fail, the thread says so once and runs as before. Priorities, highest first: the
/// audio callback 80, the input callback 75, the MIDI and clock threads 70.
namespace realtime {

constexpr int audioPriority = 80;   ///< the audio callback's
constexpr int inputPriority = 75;   ///< the audio input's callback
constexpr int midiPriority = 70;   ///< the MIDI and clock threads'
/// The cells' processing threads: just under the audio callback (they run while it does its other
/// work), above the input callback, which may run a slot too.
constexpr int cellPriority = audioPriority - 2;

/// @brief Make the calling thread SCHED_FIFO at @p priority. Once per thread is enough; safe
///        to call again. @return whether it took.
inline bool promote(int priority, const char* who)
{
    sched_param sp{};
    sp.sched_priority = priority;
    const int err = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (err != 0) {
        std::fprintf(stderr, "realtime: %s stays at normal priority (%s)\n", who, std::strerror(err));
        return false;
    }
    std::printf("realtime: %s at SCHED_FIFO %d\n", who, priority);
    return true;
}

/// @brief Promote the calling thread the first time it runs this (a callback's first call).
#define REALTIME_ONCE(priority, who)                                \
    do {                                                            \
        thread_local bool realtimeDone = false;                     \
        if (!realtimeDone) {                                        \
            realtimeDone = true;                                    \
            ::realtime::promote((priority), (who));                 \
        }                                                           \
    } while (0)

/// @brief Threads started from now on get a 1 MB stack, not the default 8 MB: with every page
///        locked (lockMemory) each stack is in RAM whole, used or not, and 35 threads at 8 MB
///        came to 272 MB. Call it first thing, before any thread starts.
inline void smallStacks()
{
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) return;
    if (pthread_attr_setstacksize(&attr, 1u << 20) != 0 || pthread_setattr_default_np(&attr) != 0)
        std::fprintf(stderr, "realtime: thread stacks left at the default\n");
    pthread_attr_destroy(&attr);
}

/// @brief Keep every page of the process in RAM: a page fault in the audio callback is a
///        dropout. Without the right to it (LimitMEMLOCK), it says so and goes on.
inline void lockMemory()
{
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        std::fprintf(stderr, "realtime: memory not locked (%s)\n", std::strerror(errno));
    else
        std::printf("realtime: memory locked\n");
}

}  // namespace realtime
