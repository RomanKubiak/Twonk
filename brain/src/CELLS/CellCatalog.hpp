#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

/// @file CellCatalog.hpp
/// @brief Every cell there is, and what each says it is: the list CONFIG > CELLS shows, grouped
///        by category.
///
/// A cell describes itself in code (cell::Descriptor), so the catalog asks each one: every
/// executable in the cells directory is run as `<cell> --describe`, which prints the descriptor as
/// JSON and exits (cell::printDescriptor), two seconds at most each. A cell that names no category
/// gets the one its capabilities point to (cell::deducedCategory: "audio effect", "midi generator"...).

/// @brief The list of cells, filled by @ref scan. Control thread.
class CellCatalog {
public:
    /// @brief One cell, as it described itself.
    struct Entry {
        std::string program;    ///< its file's name ("stardust_lpd")
        std::string name;       ///< its own ("stardust_lpd")
        std::string category;   ///< its own, or the deduced one
        bool deduced = false;   ///< it named none
        /// Audio channels it takes, those it makes, and how many of each are stereo pairs.
        unsigned audioIn = 0, audioOut = 0, pairsIn = 0, pairsOut = 0;   ///< Stereo pairs of the channels it makes.
        /// What it takes from the MIDI rings ...
        std::uint32_t midiIn = 0, midiOut = 0;   ///< ... and what it gives to them: cell::MidiKind bits.
        /// Raw MIDI devices it wants streamed in ...
        unsigned rawIn = 0, rawOut = 0;          ///< ... and out.
        bool devices = false;                    ///< it wants the device list
        /// How many parameters ...
        unsigned params = 0, meters = 0;   ///< ... and how many meters it describes.
        std::string error;      ///< why it is not usable ("" when it is)
    };

    /// @brief Ask every cell in @p dir again (default: where CellHost looks). Blocks while the
    ///        cells answer: a few ms each. Control thread.
    void scan(const std::string& dir = std::string());
    /// @brief Fill @p e from @p json (`--describe`'s output); false and @p error when it is not one.
    static bool parse(const std::string& json, Entry& e, std::string& error);
    /// @brief "NOTE CC BEND" for cell::MidiKind bits, "-" for none.
    static std::string midiKinds(std::uint32_t bits);

    const std::vector<Entry>& entries() const { return list; }   ///< In name order.
    /// @brief The usable entries by category (in name order within each).
    std::map<std::string, std::vector<const Entry*>> byCategory() const;
    /// @brief The entry of @p program, or null.
    const Entry* find(const std::string& program) const;
    std::string directory() const { return dir; }   ///< Where it last looked.

private:
    std::vector<Entry> list;
    std::string dir;
};
