#pragma once

#include "CELLS/CellHost.hpp"
#include "KeyTrigger.hpp"
#include "NoteRoutes.hpp"
#include "SESSION/Session.hpp"
#include "UI/View.hpp"

#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>


class Engine;
class Parameters;
class Transport;

/// @file NoteSources.hpp
/// @brief The NOTES page's sources of notes, as many of each as are wanted.

/// @brief One source of notes under a tab of the NOTES page: the piano roll, or a sequencer that is
///        a cell - a 1601, a Schaltwerk, a HIVE, a Dark Time.
class NoteSource {
public:
    /// @brief What it is. Sessions have the kind by its @ref kindWord, not by its number.
    enum Kind { roll, arp1601, schaltwerk, hive, darkTime, kindCount };
    static const char* kindName(int kind);    ///< "DARK TIME"
    static const char* kindWord(int kind);    ///< "darktime", as a session has it
    static const char* describe(int kind);    ///< a line on it, for the list it is added from

    /// @brief @p kind a @ref Kind, @p number from 1. NoteSources makes them.
    NoteSource(int kind, int number) : kind(kind), number(number) {}
    virtual ~NoteSource() = default;
    const int kind, number;   ///< number: from 1, among its kind; its parameters' too
    std::string name() const;   ///< @brief "1601 2".
    std::string owner() const { return std::string(kindWord(kind)) + "." + std::to_string(number); }   ///< the recorder's name for it

    virtual void draw(ImVec2 pos, ImVec2 size) = 0;   ///< its page, with its rows for the keyboard and for recording
    virtual View::LiveTarget liveTarget() const = 0;   ///< what a controller plays while its page is shown

    // --- a sequencer's ------------------------------------------------------------------------
    virtual KeyTrigger* keys() { return nullptr; }   ///< how the keyboard starts it; null for the piano roll
    virtual int lanes() const { return 0; }   ///< how many it has now: rows, tracks, octagons
    virtual std::string laneName(int lane) const { return std::to_string(lane + 1); }   ///< lane @p lane, from 0, as its panel has it
    /// @name Where each of its lanes plays, for the ROUTING page
    /// @{
    virtual bool routed(int lane) const { return lane < lanes(); }   ///< @brief Whether that lane is there to patch.
    virtual noteroutes::Route route(int lane) const { (void)lane; return {}; }   ///< what that lane plays
    virtual void setRoute(int lane, const noteroutes::Route& r) { (void)lane; (void)r; }   ///< it plays that from now on
    /// @}
    /// @brief Its settings read and the window handed to its cell. Never waits.
    virtual void begin(const SeqWindow&) {}
    /// @brief What it played into the sink; its cell is waited for until that time (CellHost::nowNs), then the core plays it.
    virtual void finish(std::int64_t, Seq1601::NoteSink&) {}
    virtual void show(std::uint64_t) {}               ///< @brief What the panel shows: what is heard by that frame.
    virtual void silence(Seq1601::NoteSink&) {}       ///< every note it holds, let go of
    virtual const CellHost* host() const { return nullptr; }   ///< its cell, null for the piano roll
    virtual std::string written() const { return {}; }  ///< @brief Its lanes' notes, for the log.
    virtual std::string status() const { return {}; }   ///< @brief How it is doing, for the log.
    virtual void restart() {}                           ///< its cell started anew; its settings stay
    /// @brief Its cell given away, so that its end can be waited for elsewhere. The source is only to be destroyed after it.
    virtual std::unique_ptr<CellHost> takeHost() { return nullptr; }
    /// @brief A message (status, data 1, data 2) on the SCHALTWERK MIDI destination.
    virtual void midiIn(int, int, int) {}

    // --- the session: lines of its own ----------------------------------------------------------
    virtual std::vector<std::string> save() const { return {}; }   ///< what its session lines say after its name, a line each
    virtual void reset() {}                           ///< @brief As new.
    virtual void load(const std::string&) {}          ///< one of those lines back

    Few<SeqWindow::Key, 32> pressed;   ///< the keyboard's, for the next window
};

/// @brief Them all: made, removed, played, saved.
///
/// Once a frame the App hands it the stretch of the transport up to its horizon. Every sequencer's
/// cell gets it first, then all are waited for up to one deadline, so they run side by side.
class NoteSources final : public SessionPart {
public:
    /// @brief None there yet. Nothing is owned: @p roll is the piano roll's page, @p notes takes what they all play.
    NoteSources(Engine& engine, Parameters& params, const Transport& transport, View& roll, Seq1601::NoteSink& notes);
    ~NoteSources() override;

    const std::vector<std::unique_ptr<NoteSource>>& all() const { return list; }   ///< in the order of the tabs
    NoteSource* find(int kind, int number) const;   ///< null: it is not there
    NoteSource* add(int kind);                ///< @brief One more, its number the first that is free.
    bool canAdd(int kind) const;              ///< @brief The piano roll is there once.
    void remove(const NoteSource* source);    ///< its notes let go of; its cell ends on a thread of its own
    void addDefaults();   ///< what a new project has: the piano roll

    /// @brief The transport's next stretch (its keys are the sources' own).
    void play(const SeqWindow& window);
    void silence();                           ///< every note of every one let go of
    /// @brief A note from a controller at tick @p tick, to those that hear it; @p channel from 0,
    ///        @p shown the source on screen (null: none is).
    void key(bool on, int note, int channel, double tick, const NoteSource* shown);
    /// @brief The SCHALTWERK MIDI destination: every Schaltwerk's effects.
    void midiIn(int status, int data1, int data2);

    std::string capture() const override;   ///< "source <kind> <number> ..." lines, one or more a source; "source none 0" for none
    /// @brief Those lines back. A source already there stays, its cell running; the others come or go. Without any line, what
    ///        every session had before sources could be added.
    void apply(const std::string& body) override;

    std::function<void(NoteSource&)> added;   ///< one put there by @ref add, not by a session
    /// @brief Whether a note of a source at a frame (0: now) is heard: a clip of the TON4BLE page may hold it back. None set: all are.
    std::function<bool(const NoteSource&, std::uint64_t frame)> lets;
    std::function<void(double)> setTempo;     ///< a Schaltwerk's pattern has one of its own

private:
    std::unique_ptr<NoteSource> make(int kind, int number);
    void retire(std::unique_ptr<NoteSource> source);

    Engine& engine;
    Parameters& params;
    const Transport& transport;
    View& rollPage;
    Seq1601::NoteSink& notes;
    std::vector<std::unique_ptr<NoteSource>> list;
    std::vector<std::future<void>> leaving;   ///< cells asked to stop: waited for on another thread
};
