#pragma once

#include "ExternalDevices.hpp"
#include "ExternalLoop.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

class Engine;
class Parameter;
class Parameters;

/// @file ExternalInserts.hpp
/// @brief The slots that hold an EXTERNAL insert: their parameters, and MEASURE's answers.

/// @brief Registers "<slot>.ext.*" while a slot's type is EXTERNAL and retires it after, as CellRack
///        does a cell's values (a session's wait in Parameters::stash until then). Control thread.
class ExternalInserts {
public:
    /// @brief Neither is owned.
    ExternalInserts(Parameters& params, Engine& engine) : params(params), engine(engine) {}

    /// @brief Insert slot @p slot (the mixer's index) is "<prefix>" ("track.2.fx1"), its type @p type.
    void addSlot(int slot, const std::string& prefix, Parameter* type) { slots.push_back({slot, prefix, type}); }
    void poll();   ///< @brief Every frame.
    /// @brief A parameter's value is now @p value; @p index is slot * external::fieldCount + field.
    void apply(int index, float value);
    /// @brief How many frames early mixer track @p track's steps are to be played: the round trips
    ///        of its own inserts that ask for it, at most @ref maxEarlySeconds.
    std::uint64_t earlyFrames(int track) const;
    static constexpr double maxEarlySeconds = 0.08;   ///< The steps are queued 0.1 s ahead.

    /// @brief A slot as its panel shows it.
    struct Item {
        std::string prefix;   ///< The slot's: "track.2.fx1".
        std::array<Parameter*, external::fieldCount> values{};   ///< By external::Field; null for one that is not registered.
        bool running = false;     ///< It has one of the loops there are (ChannelMixer::externalLoops).
        bool measuring = false;   ///< MEASURE is under way.
        std::string said;         ///< What MEASURE found, "" before it was asked.
    };
    const Item* find(const std::string& prefix) const;   ///< @brief The slot @p prefix as it is, or null when it has no EXTERNAL insert.
    /// @brief Every slot that has one, in slot order.
    std::vector<const Item*> all() const
    {
        std::vector<const Item*> out;
        for (const auto& [slot, item] : items) out.push_back(&item);
        return out;
    }
    /// @brief Time the round trip of slot @p prefix: the answer comes in Item::said. It needs a SEND and a RETURN.
    void measure(const std::string& prefix);
    /// @brief The effects on the desk by name.
    ExternalDevices& devices() { return library; }
    const ExternalDevices& devices() const { return library; }   ///< @brief The same, read-only.
    /// @brief Put device @p id in slot @p prefix, whatever is there now: EXTERNAL, with its settings, ON.
    void insert(const std::string& prefix, int id);
    /// @brief The device in slot @p prefix, or null: none, or not in the library (any more).
    const ExternalDevices::Device* deviceIn(const std::string& prefix) const;
    /// @brief A slot's settings as a device holds them.
    static ExternalDevices::Values valuesOf(const Item& item);
    /// @brief Another slot that uses the same output or input as @p item ("" none).
    std::string clash(const Item& item) const;

private:
    struct Slot {
        int slot;
        std::string prefix;
        Parameter* type;
    };
    Parameters& params;
    Engine& engine;
    std::vector<Slot> slots;
    std::map<int, Item> items;   ///< by slot
    ExternalDevices library;
};
