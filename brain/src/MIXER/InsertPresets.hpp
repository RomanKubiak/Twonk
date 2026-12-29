#pragma once

#include "CELLS/CellRack.hpp"

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

/// @file InsertPresets.hpp
/// @brief Each insert effect's presets: the ones its cell carries, and the user's own.

/// @brief The presets of the insert effects, by type (fx::Type). Control thread.
///
/// A cell's program file may carry presets in its ".twonk.presets" section (src/CELLS/runtime/Sections.S):
/// "preset NAME" lines, each followed by "id value" lines, the ids its own ("freq", not
/// "track.1.fx1.cb.freq"). They are read from the file the first time they are asked for, without
/// starting the cell. The user's own are kept in one file beside the preferences, in the same form under
/// an "effect <program>" line. A value a preset does not name is its default.
class InsertPresets final : public CellRack::PresetShelf {
public:
    /// @brief One preset of an insert effect.
    struct Preset {
        std::string name;   ///< As the panel's list shows it.
        std::vector<std::pair<std::string, float>> values;   ///< id, value
        bool mine = false;                                   ///< The user's, which can be deleted.
    };

    /// @brief Where the cells' programs are: their program's name -> its path (CellHost::defaultPath).
    using Locate = std::function<std::string(const std::string& program)>;
    /// @param locate empty: CellHost::defaultPath of each program.
    explicit InsertPresets(Locate locate = {}) : where(std::move(locate)) {}

    /// @brief Read the user's presets from @p file (missing: none). Later changes are written there.
    void load(std::string file);
    /// @brief Effect @p type's presets: its cell's, then the user's (A to Z). None for a type that is no cell.
    const std::vector<Preset>& of(int type);
    /// @brief Keep @p values as the user's preset @p name of @p type, replacing one of that name.
    ///        @return false for an empty name or a type that is no cell.
    bool save(int type, const std::string& name, std::vector<std::pair<std::string, float>> values);
    void remove(int type, const std::string& name);   ///< @brief A preset of the user's.

    // the same for any program, a synth of the POLY page say, which is no type: only the user's (CellRack::PresetShelf)
    unsigned int version() const override { return changes; }   ///< @brief From 1; another number after each change of the user's presets.
    std::vector<CellUi::Host::Preset> kept(const std::string& program) const override;
    /// @brief Keep @p values (by the cell's ids) as the user's preset @p name of @p program, over one of that name.
    ///        @return false for an empty name.
    bool keep(const std::string& program, const std::string& name, std::vector<std::pair<std::string, float>> values) override;
    void drop(const std::string& program, const std::string& name) override;   ///< @brief Delete the user's preset @p name of @p program.

    /// @brief Presets as a ".twonk.presets" section or the user's file has them, after an "effect" line.
    static std::vector<Preset> parse(const std::string& text);

    /// @brief The categories the effect list is filed in, and which one each type is in.
    static int categoryCount();
    /// @brief A category's name for the list ("FILTER"); @p category is brought within the range.
    static const char* categoryName(int category);
    /// @brief The category insert type @p type (fx::) is filed under; UTILITY for one that is in no other.
    static int categoryOf(int type);

private:
    void write() const;
    std::vector<Preset>& cached(int type);

    unsigned int changes = 1;
    Locate where;
    std::string path;
    std::map<int, std::vector<Preset>> own;         ///< the cells' presets, by type, once read
    std::map<std::string, std::vector<Preset>> user;   ///< the user's, by program
    std::map<int, std::vector<Preset>> merged;      ///< what @ref of gives
};
