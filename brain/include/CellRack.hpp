#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "CellHost.hpp"
#include "CellUi.hpp"
#include "ChannelMixer.hpp"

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
    static constexpr int maxCells = 16;   ///< Cells at one time; a slot beyond them passes its signal.

    explicit CellRack(Parameters& params);   ///< @brief Installs the cells' hook (fx::setExternal).
    ~CellRack();                             ///< @brief Stops every cell.
    CellRack(const CellRack&) = delete;
    CellRack& operator=(const CellRack&) = delete;

    /// @brief Insert slot @p slot (the mixer's index) is "<prefix>" ("track.2.fx1"), its type
    ///        parameter @p type. Once for each slot, after they are registered.
    void addSlot(int slot, const std::string& prefix, Parameter* type);
    /// @brief Start and stop cells as the slots' types are now; the engine's rate to them; every
    ///        value to a cell that has (re)started. Control thread, every frame (cheap).
    void poll(unsigned int engineRate);
    /// @brief The cell parameter registered @p index-th for slot @p slot is now @p value.
    ///        Control thread (ParamRole::cellParam, index slot * cell::maxParams + index).
    void setParam(int slot, int index, float value);
    /// @brief The tempo the panels' scripts see (core.tempo). Control thread, every frame.
    void setTempo(double bpm) { tempo = bpm; }

    /// @brief A slot's panel, for MixerView.
    struct Panel {
        CellUi* ui = nullptr;          ///< Null until the cell has been ready once.
        CellUi::Host* host = nullptr;  ///< The slot as the panel reaches it.
        bool live = false;
        std::string event;             ///< The supervisor's last word, while it is not live.
    };
    /// @brief The panel of the cell in slot @p prefix ("track.2.fx1"); its ui is null when there is
    ///        no cell there or it has not been ready yet. Control thread.
    Panel panel(const std::string& prefix);
    /// @brief Whether insert type @p type (fx::) is a cell.
    static bool isCell(int type);

    /// @brief One running cell, for CONFIG.
    struct Status {
        std::string slot;          ///< "track.2.fx1"
        std::string program;       ///< "stardust_lpd"
        bool live = false;
        int pid = 0;
        unsigned int restarts = 0;
        std::uint64_t late = 0;
        std::string event;         ///< The supervisor's last word.
    };
    std::vector<Status> status() const;   ///< @brief Every cell, in slot order. Control thread.
    void restartAll();                    ///< @brief Kill every cell; each starts again at once.

private:
    static bool hook(void* context, int slot, float* left, float* right, unsigned int frames);

    struct Cell;
    /// @brief The slot as its panel reaches it.
    struct Host final : CellUi::Host {
        CellRack* rack = nullptr;
        Cell* cell = nullptr;
        float value(int index) override;
        void setValue(int index, float value) override;
        std::string text(int index) override;
        float meter(int index) override;
        bool coreValue(const std::string& id, float& value) override;
        bool setCoreValue(const std::string& id, float value) override;
        double tempo() override;
        std::string slot() override;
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
        std::vector<float> meters;     ///< The latest readings, by the cell's index.
        std::unique_ptr<CellUi> ui;
        std::unique_ptr<Host> uiHost;
        std::string paramId(int index) const { return prefix + "." + key + "." + ids[static_cast<std::size_t>(index)]; }
    };
    struct SlotInfo {
        int slot;
        std::string prefix;
        Parameter* type;
    };
    void attach(const SlotInfo& s, int type);
    void detach(int slot);
    void bind(int slot, Cell& c);   ///< A cell has (re)started: register what is new, bind by id, send every value.

    Parameters& params;
    std::vector<SlotInfo> slots;
    std::map<int, Cell> cells;   ///< By slot. Control thread only.
    std::array<std::atomic<CellHost*>, ChannelMixer::slotCount> bySlot{};   ///< The audio thread's view.
    std::vector<std::pair<std::chrono::steady_clock::time_point, std::unique_ptr<CellHost>>> stopping;
    bool warnedFull = false;
    double tempo = 120.0;
};
