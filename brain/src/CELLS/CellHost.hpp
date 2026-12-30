#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "cell/Abi.hpp"

/// @file CellHost.hpp
/// @brief The core's side of one cell: a plugin in a process of its own (see cell/Abi.hpp).

/// @brief A block's extras for CellHost::process: the core's modulation of the cell's values,
///        its other inputs, and a synchronous block's deadline.
struct CellBlockOptions {
    std::uint64_t modMask = 0;    ///< Bit i: @c mod[i] is an offset for this block.
    const float* mod = nullptr;   ///< cell::modParams offsets, in units of each value's range.
    std::int64_t deadlineNs = 0;  ///< Synchronous: wait until this time (CellHost::nowNs) at most.
    const float* sidechain = nullptr;   ///< The block's sidechain, mono (inputs 2 and 3, cell::Block::in); null: silence.
    const float* const* feeds = nullptr;   ///< The block's four inputs one by one (cell::maxChannels), any of them null: silence. For a cell with no signal of its own.
};

/// @brief Runs one cell: makes its shared memory, starts it, watches it and starts it again.
///
/// A supervisor thread (normal priority, never realtime) starts the cell with posix_spawn,
/// the memory as its fd 3, and holds a pidfd for it: the pidfd turns readable when the cell
/// exits, however it exits, and pidfd_send_signal kills exactly that process (a pid can be
/// reused; a pidfd cannot). The supervisor kills the cell when it does not say it is ready
/// within 5 s, when its heartbeat stops for 2 s, or when a lane has had no block back for 1 s
/// while blocks went out, and starts it again after a pause that doubles with each quick
/// failure (0.5 s to 10 s; back to 0.5 s once a cell has run for 30 s).
///
/// Nothing the cell does can stall the core: @ref process never waits (it only wakes the
/// cell), and every other call is a load or a store into the shared memory.
class CellHost {
public:
    /// @param name the cell's name, for the log ("stardust_lpd").
    /// @param path its program. Starting it is the supervisor's job; the constructor returns at once.
    /// @param priority the SCHED_FIFO priority of the cell's processing threads.
    /// @param extraBytes memory shared with the cell beyond cell::Shared (see @ref extra).
    CellHost(std::string name, std::string path, int priority, std::size_t extraBytes = 0);
    ~CellHost();   ///< @brief Asks the cell to leave, then kills it if it has not within 300 ms.
    CellHost(const CellHost&) = delete;
    CellHost& operator=(const CellHost&) = delete;

    /// @brief The program of a cell called @p name: "cells/<name>" next to the running binary, or
    ///        "$TWONK_CELLS/<name>" when that is set.
    static std::string defaultPath(const std::string& name);

    /// @brief The engine's sample rate; the cell prepares again when it changes. Any thread.
    void setSampleRate(unsigned int rate);

    bool live() const;            ///< @brief Whether a cell is running and has said it is ready.
    /// @brief Bumped each time a cell becomes ready (its first start, each restart): whoever binds
    ///        parameters by id binds again when it moves.
    unsigned int generation() const;
    int pid() const;              ///< @brief The running cell's pid, 0 for none.
    unsigned int restarts() const;   ///< @brief Times the cell has been started again.
    std::uint64_t lateBlocks() const;   ///< @brief Blocks that went out dry because the cell had not finished them.
    std::string lastEvent() const;   ///< @brief The supervisor's last word ("exited (signal 11)", ...). Any thread.
    void restart();               ///< @brief Kill the cell; the supervisor starts it again. Any thread.

    /// @brief The cell's instances (0 until it has been ready once).
    int instances() const;
    /// @brief What the cell said it is when it last became ready (its parameters, widgets and
    ///        meters). False until it has been ready once. Any thread.
    bool descriptor(cell::Descriptor& out) const;
    /// @brief The index of the cell's parameter @p id, -1 when it has none. Control thread.
    int paramIndex(const std::string& id) const;
    /// @brief Set parameter @p index of @p instance, and wake the cell to take it. Control thread
    ///        only (it is the one writer).
    void setParam(int instance, int index, float value);
    /// @brief The cell's text for parameter @p index of @p instance as it now stands. False when
    ///        the cell is not live or the text was being rewritten.
    bool paramText(int instance, int index, char* out, std::size_t size) const;
    /// @brief Where the cell has parameter @p index: as set, or, for one that follows the cell's
    ///        program, what the program has. False when the cell is not live.
    bool stands(int instance, int index, float& out) const;
    /// @brief The meters of @p instance since the last call, then put back to rest. One thread
    ///        only (it is the one writer of the take count). Returns how many were written.
    int takeMeters(int instance, float* out, int capacity);
    /// @brief Waveform @p index of @p instance into @p out: how many points, 0 for none, -1 while it is being written.
    int trace(int instance, int index, float* out, int capacity) const;
    /// @brief Hold parameter @p index at @p value for @p frames from @p at in the next block (cell/Lock.hpp).
    bool sendLock(int instance, std::uint32_t at, int index, float value, std::uint32_t frames);
    /// @brief A MIDI message to @p instance, for its next block. One producer thread only.
    bool sendMidi(int instance, const cell::MidiEvent& event);
    /// @brief A MIDI message from @p instance. One consumer thread only.
    bool receiveMidi(int instance, cell::MidiEvent& event);

    /// @brief A block's extras, for @ref process and @ref beginBlock.
    using BlockOptions = CellBlockOptions;
    /// @brief Run a block of @p instance through the pipeline, in place: @p left and @p right go
    ///        to the cell, and come back as the cell's output for the block before - one block
    ///        late, always. Never waits. Returns false (and leaves the block untouched) when there
    ///        is no live cell, no such instance or the block is too long; a block the cell has not
    ///        finished in time goes out as the dry input of that block (also one block late).
    ///        @p transport is the time the block is heard at (the caller moves the transport on
    ///        by the block); the host works out cell::transportMoved itself. The audio thread;
    ///        one thread per instance. Synchronous (@ref setSynchronous), it waits for this
    ///        block's output instead, until @p options' deadline: no delay; a block that misses
    ///        it goes out dry (counted in lateBlocks). One that keeps missing is a block behind from
    ///        there on (@ref fellBehind). Between dry and the cell's sound it glides, in 2 ms.
    bool process(int instance, float* left, float* right, unsigned int frames, const cell::Transport& transport = {},
                 const BlockOptions& options = {});
    /// @name A block in two halves, for an instrument (no audio in)
    /// What @ref process does for an effect, split, so that several cells render at once while the
    /// audio thread does its other work. The audio thread, one after the other.
    /// @{

    /// @brief Send the block (@p frames, at @p transport). Never waits. False: not sent.
    ///        @p options: the core's modulation goes with it.
    bool beginBlock(int instance, unsigned int frames, const cell::Transport& transport, const BlockOptions& options = {});
    /// @brief The block's sound - synchronous: waited for until @p deadlineNs; else the block
    ///        before's. False when it is not there in time (@p left and @p right untouched).
    bool endBlock(int instance, float* left, float* right, unsigned int frames, std::int64_t deadlineNs);
    /// @brief Output @p channel of the block @ref endBlock has just given (a cell with more than a
    ///        pair has them all here), until the next @ref beginBlock; null when none came back.
    const float* output(int instance, int channel) const;
    /// @}
    /// @brief Whether @ref process waits for the cell (no delay, a deadline) or runs it a block
    ///        behind (never waiting: the default). Any thread; takes effect at the next block,
    ///        which goes straight through once.
    void setSynchronous(bool on) { behind.store(false, std::memory_order_relaxed), synchronous.store(on, std::memory_order_relaxed); }
    bool isSynchronous() const { return synchronous.load(std::memory_order_relaxed); }   ///< @brief Any thread.
    /// @brief Whether @ref process went over to a block behind by itself, as the cell kept missing the deadline. Until
    ///        @ref setSynchronous is called again. Any thread.
    bool fellBehind() const { return behind.load(std::memory_order_relaxed); }
    static std::int64_t nowNs();   ///< @brief CLOCK_MONOTONIC in ns: deadlines are in it.

    /// @brief The memory shared with the cell, for the core's MIDI service (raw ports and the
    ///        device list, see cell::RawPort): null before it exists. Only the parts the core
    ///        writes may be written.
    cell::Shared* shared() const;
    /// @brief The memory after it asked for at the start, zeroed then; null without any.
    void* extra() const;

    /// @brief Forget the block before for @p instance: the next block goes straight through, and
    ///        the cell clears its state first. For a new owner of the instance; its thread.
    void restartPipe(int instance);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    std::atomic<bool> synchronous{false};
    std::atomic<bool> behind{false};   ///< @ref fellBehind.
};
