#pragma once

#include "FxLines.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "CellCatalog.hpp"
#include "CellHost.hpp"

namespace fx { struct Timing; }
#include "runtime/Hit.hpp"
#include "DRUMS/ParamLock.hpp"
#include "CellUi.hpp"
#include "MIXER/ChannelMixer.hpp"

class InstrumentCell;
class Parameter;
class Parameters;

/// @file CellRack.hpp
/// @brief The insert effects that are cells (cell/Abi.hpp): one process per slot that has one.

/// @brief Starts and stops cells as the insert slots' effects change.
///
/// A cell effect is one of the insert types, picked like any other (today: STARDUST, the
/// stardust_lpd cell). Each slot that has one gets a cell of its own, started when the slot's
/// type becomes it and stopped when the type changes again or the slot is cleared - so there are
/// never more cells than slots using them, and none at all before one is inserted. A slot's cell
/// values are parameters of the slot ("<slot>.<key>.<id>", the key the effect's: "sd" for
/// STARDUST), registered from what the cell describes when it is first ready and retired when it
/// stops; a session's values for them wait in Parameters::stash until then. The slot's panel
/// (CellUi) is made then too, from the sections of the cell's program file.
///
/// The audio thread finds a slot's cell in an array of atomic pointers by the slot's index (one
/// acquire load); only the control thread writes it. A stopped cell's host is kept for a second
/// before it is destroyed, off the control thread, so a block still in it finishes first.
class CellRack {
public:
    static constexpr int maxCells = 32;   ///< Cells at one time; a slot beyond them passes its signal.

    explicit CellRack(Parameters& params);   ///< @brief Installs the cells' hook (fx::setExternal).
    ~CellRack();                             ///< @brief Stops every cell.
    CellRack(const CellRack&) = delete;
    CellRack& operator=(const CellRack&) = delete;

    /// @brief Insert slot @p slot (the mixer's index) is "<prefix>" ("track.2.fx1"), its type
    ///        parameter @p type. Once for each slot, after they are registered.
    void addSlot(int slot, const std::string& prefix, Parameter* type);
    /// @brief One of the POLY page's synths, @p index from 0: a cell in a slot of its own (@ref polySlot), past
    ///        every insert's, whose sound is a mixer track's. @p synth picks which (@ref polyNames, 0 none).
    ///        Once each, at the start.
    void addPoly(int index, const std::string& prefix, Parameter* synth) { slots.push_back({polySlot(index), prefix, synth}); }
    static constexpr int polyCount = synths::each;   ///< The POLY page's synths.
    /// @brief The cell of drum machine @p machine (DrumMachines.hpp), in a slot of its own after the POLY page's; there while
    ///        @p here is on. It is index polyCount + @p machine of @ref polyBegin, @ref polyEnd and @ref polyMod. Once each, at the start.
    void addMachine(int machine, const std::string& prefix, Parameter* here) { slots.push_back({polySlot(polyCount + machine), prefix, here}); }
    /// @brief The 99€ page's modular rack (Rack99.hpp), in the slot after those: there while @p here is on. It is index @ref rack99 of
    ///        @ref polyBegin and @ref polyEnd. Its inputs: @p feeds, a strip each (0 none, else the mixer's track + 1). Once, at the start.
    void addRack(const std::string& prefix, Parameter* here, const std::array<Parameter*, e99::ins>& feeds)
    {
        slots.push_back({polySlot(rack99), prefix, here});
        rackInputs = feeds;
    }
    static constexpr int rack99 = polyCount + drm::machines;   ///< The modular rack's index: past the POLY page's synths and the drum machines.
    static constexpr int rackType = 3000;   ///< @brief Its type, past every other's.
    /// @brief Output channel @p channel of the rack, after its @ref polyEnd; null: none. Audio thread.
    const float* rackOut(int channel) const { return machineOut(drm::machines, channel); }
    /// @brief The next note the rack's CV to MIDI converter has made, its frame the audio clock's (its low 32 bits). Control thread.
    bool rackMidi(cell::MidiEvent& e);
    static constexpr int machineType(int machine) { return 1000 + machine; }   ///< @brief Its type, past every insert's (fx::).
    static constexpr int synthType(int synth) { return 2000 + synth; }   ///< @brief The type of a synth that is the POLY page's alone.
    static constexpr int cellCount = polyCount + drm::machines + 1;   ///< The POLY page's synths, then the drum machines, then the modular rack.
    /// @brief A hit of a drum machine, on stream frame @p frame (0: at once). Any thread.
    ///        @p shape: its step's own pitch, decay and filter.
    void machineNote(int machine, int note, int velocity, std::uint64_t frame, const hit::Shape& shape = {});
    /// @brief A parameter lock: the value a drum machine's cell has registered as @p param (its cellParam index) held at
    ///        @p value from stream frame @p frame for @p frames, then as it is set again. Control thread.
    void machineLock(const Parameter& param, float value, std::uint64_t frame, std::uint32_t frames);
    /// @brief The values of drum machine @p machine that can be locked, with their names and groups. Control thread.
    std::vector<plock::Choice> machineChoices(int machine) const;
    /// @brief Its cell's output @p channel, after its @ref polyEnd; null: none. Audio thread.
    const float* machineOut(int machine, int channel) const;
    /// @brief The slot number of a POLY page's synth, for the mod routes: after the inserts and the drone.
    static constexpr int polySlot(int index) { return ChannelMixer::slotCount + 1 + index; }
    static std::vector<std::string> polyNames();   ///< @brief "OFF", then the synths it can have.
    static int polyType(int synth);                ///< @brief The insert type (fx::) of one of those.
    /// @brief A short MIDI message for POLY synth @p index, at the start of its next block. Any thread.
    void polyMidi(int index, const unsigned char* bytes, std::size_t count, bool addressed = false);
    /// @name The POLY page's synths, on the audio thread, each block
    /// @{

    /// @brief Value @p param modulated by @p depth times the mean of @p source over the coming block. Before @ref polyBegin.
    ///        @p param below cell::modParams; @p source has @p frames values and stays the caller's.
    void polyMod(int index, int param, float depth, const float* source, unsigned int frames);
    /// @brief Hand it the block: it renders on another core meanwhile. Never waits.
    ///        @p blockStart: the stream frame it begins on, for a machine's hits.
    void polyBegin(int index, unsigned int frames, const cell::Transport& now, std::uint64_t blockStart = 0);
    /// @brief Its sound, waited for until @p deadlineNs. False: none (no synth, down or late).
    bool polyEnd(int index, float* left, float* right, unsigned int frames, std::int64_t deadlineNs);
    /// @}
    /// @brief An instrument that is a cell (not owned; it outlives every call here): polled,
    ///        listed and restarted with the slots' cells. Once each, at the start.
    void addInstrument(InstrumentCell* instrument) { instruments.push_back(instrument); }
    /// @brief Start and stop cells as the slots' types are now; the engine's rate to them; every
    ///        value to a cell that has (re)started. Control thread, every frame (cheap).
    void poll(unsigned int engineRate);
    /// @brief The cell parameter registered @p index-th for slot @p slot is now @p value.
    ///        Control thread (ParamRole::cellParam, index slot * cell::maxParams + index).
    void setParam(int slot, int index, float value);
    /// @brief The transport the panels' scripts see (core.tempo, core.beat, core.running).
    ///        Control thread, every frame.
    void setTransport(double bpm, double beatNow, bool isRunning) { tempo = bpm, beat = beatNow, running = isRunning; }

    /// @brief A slot's panel, for MixerView.
    struct Panel {
        CellUi* ui = nullptr;          ///< Null until the cell has been ready once.
        CellUi::Host* host = nullptr;  ///< The slot as the panel reaches it.
        bool live = false;   ///< Whether the cell is running and has said it is ready.
        std::string event;             ///< The supervisor's last word, while it is not live.
        /// The slot's SC TRACK (OFF, then every mixer track by name) for a cell that takes a
        /// sidechain (Descriptor::channelsIn 4); null for one that does not.
        Parameter* sidechain = nullptr;
        /// Its MIDI line (0 none, 1 - fxlines::count), for an insert cell that takes notes; else null.
        Parameter* line = nullptr;
    };
    /// @brief An insert as the ROUTING page patches it: what it has besides the slot's own signal.
    struct Port {
        int slot;   ///< The insert slot (the mixer's index).
        std::string prefix;        ///< "track.2.fx1"
        int type;                  ///< fx::
        std::string key;           ///< its values' ("tb")
        Parameter* sidechain;      ///< as in @ref Panel
        Parameter* line;   ///< Its MIDI line, as in @ref Panel.
    };
    /// @brief The inserts whose cell takes a sidechain or MIDI, in slot order. Control thread.
    std::vector<Port> ports() const;
    /// @brief Whether @p id is where a slot's sidechain or MIDI comes from: the ROUTING page's, so no preset has it.
    static bool isRouting(const std::string& id);
    unsigned linesVersion() const { return linesChanged; }   ///< @brief Bumped when an effect takes or leaves a line.
    /// @brief The panel of the cell in slot @p prefix ("track.2.fx1"); its ui is null when there is
    ///        no cell there or it has not been ready yet. Control thread.
    Panel panel(const std::string& prefix);
    /// @brief Whether insert type @p type (fx::) is a cell.
    static bool isCell(int type);
    /// @brief The program of insert type @p type ("alienator"), null when it is not a cell.
    static const char* program(int type);
    /// @brief Whether insert type @p type's panel has a rack strip (its Lua an onRack), read once from its program
    ///        file: known before the cell runs, so that its row has its height from the start. Control thread.
    static bool hasRack(int type);
    /// @brief The key of insert type @p type's values ("sd": "<slot>.sd.<id>"), null when it is not a cell.
    static const char* key(int type);

    /// @brief One running cell, for CONFIG.
    struct Status {
        std::string slot;          ///< "track.2.fx1"
        std::string program;       ///< "stardust_lpd"
        bool live = false;   ///< Whether it is running and has said it is ready.
        int pid = 0;   ///< Its process, 0 for none.
        unsigned int restarts = 0;   ///< Times it has been started again.
        std::uint64_t late = 0;    ///< Blocks that went out dry (pipelined: late; synchronous: past the deadline).
        bool synchronous = false;  ///< Waited for (no delay), or a block behind.
        bool behind = false;       ///< ... by itself, as it kept missing (CellHost::fellBehind).
        std::string event;         ///< The supervisor's last word.
    };
    std::vector<Status> status() const;   ///< @brief Every cell, in slot order. Control thread.
    void restartAll();                    ///< @brief Kill every cell; each starts again at once.
    /// @brief Every cell there is, as each describes itself (scan it to fill it). Control thread.
    CellCatalog& catalog() { return cellCatalog; }

    /// @brief What gives cells their MIDI devices (the list, and raw devices as byte streams; see
    ///        cell::RawPort). The core's is CellMidi; without one, a cell that asks gets nothing.
    struct MidiService {
        virtual ~MidiService() = default;
        /// @brief A live cell whose descriptor @p d asks for devices: act on what it asks. Each poll.
        virtual void serve(CellHost& host, const cell::Descriptor& d) = 0;
        /// @brief @p host is going: close what it had. Before it is destroyed.
        virtual void forget(CellHost& host) = 0;
    };
    void setMidiService(MidiService* service) { midi = service; }   ///< Not owned. Control thread.

    /// @brief Where the user's presets of a program are kept, for the panels that ask (Lua's mine.*): InsertPresets.
    struct PresetShelf {
        virtual ~PresetShelf() = default;
        virtual unsigned int version() const = 0;   ///< Another number whenever the presets have changed.
        virtual std::vector<CellUi::Host::Preset> kept(const std::string& program) const = 0;   ///< A to Z.
        /// Keeps @p values (by the cell's ids) as preset @p name, over one of that name. @return false when it cannot, for an
        /// empty name say.
        virtual bool keep(const std::string& program, const std::string& name, std::vector<std::pair<std::string, float>> values) = 0;
        virtual void drop(const std::string& program, const std::string& name) = 0;   ///< Deletes preset @p name.
    };
    void setPresetShelf(PresetShelf* s) { shelf = s; }   ///< Not owned. Control thread.

    /// @brief A short MIDI message (status first, @p count bytes) for every running cell that
    ///        takes its kind (Descriptor::midiIn), at the start of its next block; each cell
    ///        picks its own channel. The MIDI hub's thread, only (each cell's ring has one writer).
    void midiIn(const unsigned char* bytes, std::size_t count);
    /// @brief The same for the one cell on line @p line (from 0; FxLines.hpp), whatever channel it listens to.
    void midiLine(int line, const unsigned char* bytes, std::size_t count);

    /// @brief Share of a block's time by which a synchronous cell must be done, counted from the
    ///        block's start (the rest is the core's).
    static constexpr double syncShare = 0.6;
    /// @brief The same for an insert: one after the other, a group's and the master's last of all, and hardly anything
    ///        is left to do after them (0.1 ms on the brain), so they have more.
    static constexpr double insertShare = 0.85;
    /// @brief Run @p program's cells a block behind (@p on) or waited for, without delay (the
    ///        default). Running ones change at their next block. Control thread.
    void setPipelined(const std::string& program, bool on);
    /// @brief Whether @p program's cells run a block behind: always (@ref alwaysPipelined), or as set.
    bool pipelined(const std::string& program) const { return alwaysPipelined(program) || pipelinedPrograms.count(program) != 0; }
    /// @brief A program too slow to be waited for within @ref syncShare: always a block behind (the
    ///        JD-990: half of the brain's block on average, 85 % at its worst; the M1: 27 and 44 %; the Virus C: 55 and 90 %; the VALVE: up to 30 and 50 %; the drum machines, whose hits are sent as much ahead).
    static bool alwaysPipelined(const std::string& program) { return program == "jd990" || program == "korgm1" || program == "virusc" || program == "valve" || program == "pro600" || program == "dexed" || program == "ppg" || drm::find(program) >= 0; }
    std::string pipelinedList() const;                  ///< @brief "a,b": the programs run a block behind, for Prefs.
    void setPipelinedList(const std::string& list);     ///< @brief ... and back.
    /// @brief The values of the cell in slot @p slot, by the cell's index, as the mod matrix names
    ///        them ("MB THRESH"); empty while there is none or it has not been ready. Control thread.
    std::vector<std::string> modNames(int slot) const;

private:
    static bool hook(void* context, int slot, float* left, float* right, unsigned int frames, const fx::Timing& timing,
                     const float* mod, std::uint64_t modMask);

    struct Cell;
    /// @brief The slot as its panel reaches it.
    struct Host final : CellUi::Host {
        CellRack* rack = nullptr;
        Cell* cell = nullptr;
        float value(int index) override;
        void setValue(int index, float value) override;
        std::string text(int index) override;
        float stands(int index) override;
        float meter(int index) override;
        int trace(int index, float* out, int capacity) override;
        bool coreValue(const std::string& id, float& value) override;
        bool setCoreValue(const std::string& id, float value) override;
        std::vector<std::pair<int, std::string>> choices(const std::string& id) override { return rack->coreChoices ? rack->coreChoices(id) : std::vector<std::pair<int, std::string>>{}; }
        double tempo() override;
        std::string folder() override;
        double beat() override;
        bool running() override;
        std::string slot() override;
        void play(int note, int velocity) override;
        unsigned int presetsVersion() override;
        std::vector<Preset> presets() override;
        bool savePreset(const std::string& name, std::vector<std::pair<std::string, float>> values) override;
        void removePreset(const std::string& name) override;
        Parameter* param(int index);   ///< The core's parameter for the cell's parameter @p index.
    };
    struct Cell {
        std::string prefix;            ///< "track.2.fx1"
        std::string program, key;      ///< "stardust_lpd", "sd"
        std::string path;
        std::unique_ptr<CellHost> host;
        cellui::Sections sections;     ///< Read from the program file once, as the cell starts.
        cell::Descriptor desc{};       ///< As the cell last said (valid once registered).
        bool registered = false;
        std::vector<std::string> ids;  ///< The cell's parameters registered, in order (by our index).
        std::vector<float> values;     ///< ... their values.
        std::vector<int> bound;        ///< Our index -> the cell's, -1 unbound.
        unsigned int boundGeneration = 0;
        std::vector<Parameter*> own;   ///< The core's parameter for each of the cell's, as of @ref ownVersion of the list of parameters.
        std::uint64_t ownVersion = ~std::uint64_t{0};
        std::vector<float> meters;     ///< The latest readings, by the cell's index.
        Parameter* sidechain = nullptr;   ///< "<prefix>.<key>.sc.track", for a cell that takes a sidechain.
        Parameter* line = nullptr;        ///< "<prefix>.<key>.midi.line", for one that takes notes.
        std::unique_ptr<CellUi> ui;
        std::unique_ptr<Host> uiHost;
        std::string paramId(int index) const { return prefix + "." + key + "." + ids[static_cast<std::size_t>(index)]; }
    };
    struct SlotInfo {
        int slot;
        std::string prefix;
        Parameter* type;
    };
    static int typeOf(const SlotInfo& s);   ///< The insert type the slot is to have now.
    void attach(const SlotInfo& s, int type);
    void detach(int slot);
    void bind(int slot, Cell& c);   ///< A cell has (re)started: register what is new, bind by id, send every value.

    Parameters& params;
    PresetShelf* shelf = nullptr;
    CellCatalog cellCatalog;
    MidiService* midi = nullptr;
    std::vector<SlotInfo> slots;
    std::vector<InstrumentCell*> instruments;
public:
    /// @brief Cells that are someone else's, for the list (the note sequencers'): it adds theirs.
    std::function<void(std::vector<Status>&)> others;
    std::function<void()> restartOthers;   ///< Kills the cells of @ref others, for @ref restartAll; each starts again.
    /// @brief What a value of the core's can be now, with names, for the panels that ask (Lua's core.choices).
    std::function<std::vector<std::pair<int, std::string>>(const std::string& id)> coreChoices;
private:
    std::map<int, Cell> cells;   ///< By slot. Control thread only.
    static constexpr int rackSlots = ChannelMixer::slotCount + 1 + cellCount;   ///< the POLY page's and the drum machines' the last (polySlot)
    std::array<std::atomic<CellHost*>, rackSlots> bySlot{};   ///< The audio thread's view.
    std::array<std::atomic<std::uint32_t>, rackSlots> midiKinds{};   ///< What each slot's cell takes (cell::MidiKind), for midiIn.
    std::vector<std::array<std::atomic<Parameter*>, cell::lastKnob - cell::firstKnob + 1>> knobs{static_cast<std::size_t>(ChannelMixer::slotCount)};   ///< What controllers turn in each slot (cell::midiKnobs); a Parameter is never destroyed.
    std::array<std::atomic<int>, fxlines::count> lineSlot{};   ///< The slot on each MIDI line, -1 none.
    unsigned linesChanged = 0;
    void giveLines();   ///< Every cell that takes notes on a line of its own; the names (fxlines).
    void sendTo(std::size_t slot, const cell::MidiEvent& e, std::uint32_t kind);
    std::array<std::atomic<int>, rackSlots> sidechainTrack{};   ///< Each slot's sidechain, the mixer's track; -1 none.
    std::array<Parameter*, e99::ins> rackInputs{};
    std::array<std::atomic<int>, e99::ins> rackFeeds{};   ///< The rack's inputs: the mixer's track + 1, 0 none.
    struct Poly {
        // its messages: any thread writes (under the lock), the audio thread reads
        std::mutex writers;
        std::array<cell::MidiEvent, 256> notes{};
        std::atomic<unsigned> head{0}, tail{0};
        // the audio thread's own
        std::array<float, cell::modParams> mods{};
        std::uint64_t mask = 0;
        CellHost* host = nullptr;   ///< Where this block went, null: nowhere.
    };
    std::array<Poly, cellCount> polys;
    /// @brief A drum machine's hits, sent up to a tenth of a second ahead.
    struct TimedNote {
        std::uint64_t frame;
        std::uint8_t note, velocity;
        hit::Shape shape;
        int param = -1;   ///< A parameter lock instead of a hit: the cell's own index,
        float value = 0.0f;
        std::uint32_t frames = 0;   ///< and how long it holds.
    };
    struct Timed {
        std::mutex writers;
        std::vector<TimedNote> ring = std::vector<TimedNote>(4096);   ///< A lookahead's: sixteen tracks' locks with STUTTER are many.
        std::atomic<unsigned> head{0}, tail{0};
        std::vector<TimedNote> waiting = std::vector<TimedNote>(4096);   ///< The audio thread's: by frame.
        std::size_t count = 0;
    };
    std::array<Timed, drm::machines> timed;
    static constexpr int locksPerBlock = 60;   ///< The cell's MIDI ring has room for the notes beside these.
    void queue(int machine, const TimedNote& event);
    void sendTimed(int machine, CellHost* host, std::uint64_t from, unsigned int frames);
    std::vector<std::pair<std::chrono::steady_clock::time_point, std::unique_ptr<CellHost>>> stopping;
    bool warnedFull = false;
    std::set<std::string> pipelinedPrograms;   ///< Run a block behind; the rest are waited for.
    std::atomic<double> engineRate{0.0};       ///< For the audio thread's deadlines.
    double tempo = 120.0;
    double beat = 0.0;
    bool running = false;
};
