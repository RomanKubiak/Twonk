#pragma once

/// @file StallWatch.hpp
/// @brief What the app was doing when it crashed or stopped: backtraces into the log.
///
/// The UI thread drains the MIDI inputs, runs the sequencer and sends the parameters: when it
/// stops, everything stops with it, and the log only shows the inputs overflowing. So:
///  - a crash (SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT) writes the crashing thread's stack to
///    stderr before the process dies as it would have;
///  - a watchdog thread sees when the UI thread has not finished a frame for a while, and has it
///    write its own stack (a signal to that thread), once per stall, and again every 30 s while
///    it lasts.
/// The frames print as "groovecan(function+0x..) [address]"; `addr2line -f -C -e groovecan
/// <offset>` turns an offset into a line where the build has debug info.
namespace stallwatch {

/// @brief The crash handlers, and which thread is the UI's (the caller's). Once, at start.
void install();
/// @brief A frame was finished. The UI thread, once per frame.
void beat();
/// @brief Start the watchdog: a stall is a frame taking longer than @p seconds.
void start(double seconds = 5.0);

}  // namespace stallwatch
