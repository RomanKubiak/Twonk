#pragma once

#include "CellHost.hpp"
#include "ACID/AVR/Avr.hpp"
#include "ACID/LAIKA/Laika.hpp"
#include "ACID/LAMA/Lama.hpp"
#include "ACID/MANGLER/Mangler.hpp"
#include "ACID/PIF/Pif.hpp"
#include "ACID/PROONE/ProOne.hpp"
#include "ACID/VCS3/Vcs3.hpp"
#include "ACID/WASP/Wasp.hpp"
#include "cell/Instrument.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

/// @file SynthCell.hpp
/// @brief The core's stand-ins for the synths that run as cells (the Pro-One, the Wasp, the PIF,
///        the Laika, the Lama, the VCS3, the MANGLER and the AVR): the synth's own calls, and behind them a process.

/// @brief One instrument cell: started while it is on, stopped a few seconds after it is off and
///        silent.
///
/// The core's threads (the parameters, the MIDI hub, the panels) set controls and play notes here
/// at any time, and the panels read what the synth shows; none of them touches the cell. The audio
/// thread alone does: at the block's start @ref begin hands every control, the notes since and the
/// transport to the cell, which renders on another core while the engine does its other work, and
/// @ref end takes the sound and the states. A cell that is late, down or restarting is silent.
class InstrumentCell {
public:
    /// @param program the cell's ("wasp"). @param slot how CONFIG calls it ("ACID wasp").
    /// @param controls the synth's own controls; a program with another number is not used.
    /// @param extraBytes memory shared with the cell besides the panel block (CellHost::extra).
    InstrumentCell(std::string program, std::string slot, int controls, std::size_t extraBytes = 0);
    ~InstrumentCell();
    InstrumentCell(const InstrumentCell&) = delete;
    InstrumentCell& operator=(const InstrumentCell&) = delete;

    // --- the control thread -------------------------------------------------------------------
    /// @brief Start or stop the cell, as it is on or off; @p rate the engine's (0: not running).
    ///        Every frame.
    void poll(unsigned int rate);
    void setPipelined(bool on);   ///< @brief Run a block behind instead of waited for (see CellHost).
    const std::string& program() const { return name; }   ///< @brief The cell's program ("wasp").
    const std::string& slot() const { return label; }   ///< @brief How CONFIG calls it ("ACID wasp").
    const CellHost* cell() const { return host.get(); }   ///< @brief The running cell's host, or null.
    /// @brief The memory shared with the cell besides the panel block (null: no cell, or none
    ///        asked for). The control thread; a new host has new memory.
    void* extra() const { return host ? host->extra() : nullptr; }
    void restart() { if (host) host->restart(); }         ///< @brief Kill the cell; it starts again.

    // --- any thread -----------------------------------------------------------------------------
    /// @brief Set control @p c (the synth's own, or a cell::ctl one); the cell has it with its next block. @p c is not checked.
    void control(int c, float v) { values[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    /// @brief Control @p c as last set, not as modulated or locked. @p c is not checked.
    float control(int c) const { return values[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    /// @brief State @p s (cell::st...) as the cell left it after the last block taken. @p s is not checked.
    float state(int s) const { return states[static_cast<std::size_t>(s)].load(std::memory_order_relaxed); }
    /// @brief Play a note at the start of the next block; velocity 0 ends it. Dropped when 256 messages wait already.
    void noteOn(int note, int velocity) { send(velocity > 0 ? 0x90 : 0x80, note, velocity); }
    /// @brief End a note at the start of the next block.
    void noteOff(int note) { send(0x80, note, 0); }
    /// @brief End every note (controller 123).
    void allNotesOff() { send(0xB0, 123, 0); }

    // --- the audio thread ---------------------------------------------------------------------
    /// @brief An event at its own frame of the coming block (a drum hit, cell/Drum.hpp), sent at
    ///        @ref begin after the notes. @return false when the block has no more room for one.
    bool sendAt(const cell::MidiEvent& event)
    {
        if (timedCount == timed.size()) return false;
        timed[timedCount++] = event;
        return true;
    }
    /// @brief Control @p c at @p v for the coming block only, over what it is set to (a parameter lock).
    void hold(int c, float v)
    {
        if (c >= 0 && c < controlCount && heldCount < held.size()) held[heldCount++] = {c, v};
    }
    /// @brief The block is @p frames from @p now: hand it to the cell. Never waits.
    void begin(unsigned int frames, const cell::Transport& now);
    /// @brief Its sound, waited for until @p deadlineNs (CellHost::nowNs).
    /// @return false when there is nothing to hear (off and silent, or no cell). A block that comes too late is silence, and true.
    bool end(float* left, float* right, unsigned int frames, std::int64_t deadlineNs);

protected:
    std::array<std::atomic<float>, cell::maxControls> values{};   ///< The controls by index, as last set.
    std::array<std::atomic<float>, cell::maxStates> states{};   ///< The states by index, as last taken from the cell.
    std::atomic<unsigned> recorded{0};   ///< bumped for each note the cell recorded into its memory

private:
    void send(int status, int d1, int d2);
    void clearStates();
    static constexpr auto idleStop = std::chrono::seconds(3);    ///< off and silent this long: stopped
    static constexpr auto stopGrace = std::chrono::seconds(1);   ///< a stopped cell's host lives this long more

    std::string name, label;
    int controlCount;
    std::size_t extraBytes = 0;
    bool pipelined = false;
    std::unique_ptr<CellHost> host;
    bool refused = false;   ///< the program is not the one this core was built with
    std::chrono::steady_clock::time_point lastNeeded{};
    std::unique_ptr<CellHost> stopping;
    std::chrono::steady_clock::time_point stoppedAt{};
    std::atomic<CellHost*> live{nullptr};     ///< the audio thread's view
    std::atomic<bool> sounding{false};        ///< it is on, or its release is still heard

    // the notes: several threads write (under the lock), the audio thread reads
    std::mutex writers;
    std::array<cell::MidiEvent, 256> notes{};
    std::atomic<unsigned> noteHead{0}, noteTail{0};

    // the audio thread's own
    std::array<cell::MidiEvent, 128> timed{};   ///< see sendAt
    std::size_t timedCount = 0;
    std::array<std::pair<int, float>, 64> held{};   ///< see hold
    std::size_t heldCount = 0;
    CellHost* blockHost = nullptr;   ///< where this block went, null: nowhere
    CellHost* memoryHost = nullptr;  ///< the cell the memory's version below is of
    unsigned int memoryGeneration = 0;
    float memoryVersion = 0.0f;
};

/// @brief The stand-in for a synth @p S: its name for every call the core makes.
template <class S> class SynthCell : public InstrumentCell {
public:
    using Synth = S;   ///< The synth it stands for: its controls, their ranges and defaults.
    /// @brief A control that reads and writes as the synth's atomic does.
    template <class T> struct Value {
        InstrumentCell& owner;   ///< Whose control it is; not owned.
        int index;   ///< Which control.
        /// @brief Set it. Any thread; the memory order asked for is ignored (relaxed).
        void store(T v, std::memory_order = std::memory_order_relaxed) { owner.control(index, static_cast<float>(v)); }
        /// @brief Read it back as last set. The same.
        T load(std::memory_order = std::memory_order_relaxed) const { return static_cast<T>(owner.control(index)); }
    };
    /// @brief Every control starts at the synth's default. See InstrumentCell for the names.
    SynthCell(std::string program, std::string slot, std::size_t extraBytes = 0) : InstrumentCell(std::move(program), std::move(slot), S::controlCount, extraBytes)
    {
        for (int c = 0; c < S::controlCount; ++c) control(c, S::spec(c).def);
    }
    /// @brief Set control @p c of the synth's own; any other index is ignored. Any thread.
    void set(int c, float v) { if (c >= 0 && c < S::controlCount) control(c, v); }
    /// @brief Control @p c as last set; @p c is not checked. Any thread.
    float get(int c) const { return control(c); }
    Value<bool> on{*this, cell::ctlOn};   ///< Whether it plays; its cell runs while it is on.
    Value<float> midiBend{*this, cell::ctlBend};   ///< The pitch wheel, -1 to 1.

    void sqMonitor(bool on) { control(cell::ctlMonitor, on ? 1.0f : 0.0f); }   ///< @brief Being recorded: the keys are heard.

    // the step sequencer's buttons (the screen's thread: the one writer of the counts)
    void sqReset() { count(cell::ctlResets); }   ///< @brief Back to the first step.
    void sqAdvance() { count(cell::ctlAdvances); }   ///< @brief One step on.
    void sqJump(int step) { control(cell::ctlJumpTo, static_cast<float>(step)); count(cell::ctlJumps); }   ///< @brief To step @p step.

    // what it shows
    int sqStepShown() const { return static_cast<int>(state(cell::stSeqStep)); }   ///< @brief The sequencer's step, -1 for none.
    bool sqHaltedShown() const { return state(cell::stSeqHalted) >= 0.5f; }   ///< @brief Whether the sequencer is halted.
    bool gateShown() const { return state(cell::stGate) >= 0.5f; }   ///< @brief Whether the gate is open.
    float lfoShown() const { return state(cell::stLfo); }   ///< @brief The LFO's light.
    int noteShown() const { return static_cast<int>(state(cell::stNote)); }   ///< @brief The note its screen shows, -1 for none.
    int stepShown() const { return static_cast<int>(state(cell::stStep)); }   ///< @brief The step its screen shows, -1 for none.

protected:
    /// @brief One more press of the button counted in control @p c: the cell acts on the difference, so none is lost.
    void count(int c) { control(c, control(c) + 1.0f); }
};

/// @brief The Pro-One's: its memory too, kept here as the cell records it.
class ProOneCell final : public SynthCell<ProOne> {
public:
    /// @param slot how CONFIG calls it. The memory starts as the factory's.
    explicit ProOneCell(std::string slot = "ACID pro-one");
    Value<float> bend{*this, cell::ctlBend};   ///< The pitch wheel, -1 to 1, by ProOne's name for it.
    /// @brief The memory as it is now (see ProOne::memory).
    void memory(std::array<int, ProOne::memorySize>& notes, int& seq1, int& seq2) const;
    /// @brief Replace it (a session loaded). The control thread.
    void setMemory(const std::array<int, ProOne::memorySize>& notes, int seq1, int seq2);
    /// @brief Bumped each time the cell has recorded into it.
    unsigned memoryVersion() const { return recorded.load(std::memory_order_acquire); }
};
