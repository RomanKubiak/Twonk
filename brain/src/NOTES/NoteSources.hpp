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
    enum Kind { roll, arp1601, schaltwerk, hive, darkTime, kindCount };
    static const char* kindName(int kind);    ///< "DARK TIME"
    static const char* kindWord(int kind);    ///< "darktime", as a session has it
    static const char* describe(int kind);

    NoteSource(int kind, int number) : kind(kind), number(number) {}
    virtual ~NoteSource() = default;
    const int kind, number;   ///< number: from 1, among its kind; its parameters' too
    std::string name() const;   ///< @brief "1601 2".
    std::string owner() const { return std::string(kindWord(kind)) + "." + std::to_string(number); }   ///< the recorder's name for it

    virtual void draw(ImVec2 pos, ImVec2 size) = 0;
    virtual View::LiveTarget liveTarget() const = 0;

    // --- a sequencer's ------------------------------------------------------------------------
    virtual KeyTrigger* keys() { return nullptr; }
    virtual int lanes() const { return 0; }
    virtual std::string laneName(int lane) const { return std::to_string(lane + 1); }
    /// @name Where each of its lanes plays, for the ROUTING page
    /// @{
    virtual bool routed(int lane) const { return lane < lanes(); }   ///< @brief Whether that lane is there to patch.
    virtual noteroutes::Route route(int lane) const { (void)lane; return {}; }
    virtual void setRoute(int lane, const noteroutes::Route& r) { (void)lane; (void)r; }
    /// @}
    virtual void begin(const SeqWindow&) {}
    virtual void finish(std::int64_t, Seq1601::NoteSink&) {}
    virtual void show(std::uint64_t) {}               ///< @brief What the panel shows: what is heard by that frame.
    virtual void silence(Seq1601::NoteSink&) {}
    virtual const CellHost* host() const { return nullptr; }
    virtual std::string written() const { return {}; }  ///< @brief Its lanes' notes, for the log.
    virtual std::string status() const { return {}; }   ///< @brief How it is doing, for the log.
    virtual void restart() {}
    virtual std::unique_ptr<CellHost> takeHost() { return nullptr; }
    virtual void midiIn(int, int, int) {}

    // --- the session: lines of its own ----------------------------------------------------------
    virtual std::vector<std::string> save() const { return {}; }
    virtual void reset() {}                           ///< @brief As new.
    virtual void load(const std::string&) {}

    Few<SeqWindow::Key, 32> pressed;   ///< the keyboard's, for the next window
};

/// @brief Them all: made, removed, played, saved.
///
/// Once a frame the App hands it the stretch of the transport up to its horizon. Every sequencer's
/// cell gets it first, then all are waited for up to one deadline, so they run side by side.
class NoteSources final : public SessionPart {
public:
    NoteSources(Engine& engine, Parameters& params, const Transport& transport, View& roll, Seq1601::NoteSink& notes);
    ~NoteSources() override;

    const std::vector<std::unique_ptr<NoteSource>>& all() const { return list; }
    NoteSource* find(int kind, int number) const;
    NoteSource* add(int kind);                ///< @brief One more, its number the first that is free.
    bool canAdd(int kind) const;              ///< @brief The piano roll is there once.
    void remove(const NoteSource* source);
    void addDefaults();

    /// @brief The transport's next stretch (its keys are the sources' own).
    void play(const SeqWindow& window);
    void silence();
    /// @brief A note from a controller at tick @p tick, to those that hear it; @p shown: the source on screen.
    void key(bool on, int note, int channel, double tick, const NoteSource* shown);
    /// @brief The SCHALTWERK MIDI destination: every Schaltwerk's effects.
    void midiIn(int status, int data1, int data2);

    std::string capture() const override;
    void apply(const std::string& body) override;

    std::function<void(NoteSource&)> added;   ///< one put there by @ref add, not by a session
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
