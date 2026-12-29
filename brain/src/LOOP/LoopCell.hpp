#pragma once

#include "CELLS/CellHost.hpp"
#include "Looper.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

/// @file LoopCell.hpp
/// @brief An insert effect that is a cell, run on the loop being edited.

/// @brief A cell (an insert type that runs as a process, see CellRack) as the looper's effect:
///        heard live on the loop being edited, and rendered into it by APPLY FX.
///
/// It has a cell process of its own, apart from the mixer's slots, so the loop editor can use
/// an effect whatever the slots run. Its values are the editor's knobs (0..1 each, over the
/// value's range); they are not session parameters. Live, the loop's block waits for the cell
/// (synchronous, no delay) until half the block's time has gone, then goes out dry.
class LoopCell : public LoopInsert {
public:
    /// @brief Start the cell for insert type @p type (one of CellRack's programs) at @p rate.
    ///        Returns at once; the cell becomes ready a little later (@ref ready).
    LoopCell(int type, unsigned int rate);
    ~LoopCell() override;   ///< @brief Waits for the cell to leave (up to ~300 ms): not on the audio thread.

    /// @brief Whether insert type @p type can be a LoopCell.
    static bool supports(int type);

    int type() const { return type_; }   ///< @brief The insert type it runs (fx::).
    /// @brief Whether the cell is up and its values given to it. Control thread: binds the cell's
    ///        values when it has (re)started, so call it each frame.
    bool ready();
    /// @brief The cell's parameters (0 before it has been ready once).
    int count() const { return static_cast<int>(desc.paramCount); }
    const cell::ParamInfo& info(int i) const { return desc.params[i]; }   ///< @brief Parameter @p i as the cell describes it, @p i below @ref count.
    /// @brief Value @p i, 0..1 over its range. Control thread.
    float value(int i) const { return values[static_cast<std::size_t>(i)]; }
    /// @brief Set value @p i (0..1) and give it to the cell. Control thread.
    void setValue(int i, float v);
    /// @brief Every value, 0..1 (for a copy of this effect).
    const std::vector<float>& allValues() const { return values; }
    /// @brief Value @p i as the cell shows it ("104.00 Hz"); the bare number until it says.
    std::string text(int i) const;

    /// @brief The loop's block, through the cell, in place (the audio thread).
    void process(float* left, float* right, unsigned int frames) override;

    /// @brief Run @p frames of @p left / @p right through a fresh cell of @p type with @p values
    ///        (0..1 each, as @ref allValues), in place. Control thread; it waits for the cell
    ///        (up to 5 s to start, and for each block). False, with @p error, when it could not.
    static bool render(int type, unsigned int rate, const std::vector<float>& values, float* left, float* right,
                       std::size_t frames, std::string& error);

private:
    float actual(int i) const;   ///< value @p i in the cell's own units
    int type_;
    unsigned int rate;
    std::unique_ptr<CellHost> host;
    cell::Descriptor desc{};
    std::vector<float> values;
    std::vector<int> bound;   ///< the cell's index of each value
    unsigned int boundGeneration = 0;
};
