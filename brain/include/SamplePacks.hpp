#pragma once

#include <cstdint>
#include <string>
#include <vector>

/// @file SamplePacks.hpp
/// @brief Catalog of drum-machine SFZ packs and their sounds, loaded from the deployed packs/.

/// @brief The colour of each aspect of a track (packed like ImU32), from the SFZ's `<twonk>` block.
struct TrackPalette {
    std::uint32_t backdrop = 0xFFF0EEEDu;    ///< Row behind the steps.
    std::uint32_t off = 0xFFE0DCDAu;         ///< Off step.
    std::uint32_t offAlt = 0xFFD1CBC8u;      ///< Off step on alternate beats.
    std::uint32_t on = 0xFF1F5CFFu;          ///< On step.
    std::uint32_t playhead = 0xFF111111u;    ///< Playhead.
    std::uint32_t mark = 0xFF111111u;        ///< Mark on a step with its own settings.
    std::uint32_t header = 0xFF1F5CFFu;      ///< Track hexagon.
    std::uint32_t headerText = 0xFFFFFFFFu;  ///< Text on the track hexagon.
    std::uint32_t accent = 0xFF1F5CFFu;      ///< Sliders and highlights while editing the track.
};

/// @brief One sound within a machine (e.g. kick), mapped to a note; its variations are on that
///        note's velocity range.
struct Sound {
    int note = 36;          ///< MIDI note the sound is triggered on.
    std::string name;       ///< Display name (kick, snare, ...).
    int variations = 1;     ///< Number of sample variations spread across velocity.
    std::string shortName;  ///< Short name shown on the track, e.g. "BD".
    std::string group;      ///< What the picker files it under in a large pack ("MINIMAL"), or "".
    TrackPalette palette;   ///< Colours of a track playing this sound.
    bool tab = false;       ///< One of those a kit tab starts with (when a pack marks any).
};

/// @brief One drum machine: a single SFZ file plus its sounds.
struct Machine {
    std::string sfzPath;        ///< Absolute path to the machine's .sfz.
    std::string name;           ///< Machine id (tr808, tr909, ...).
    std::string displayName;    ///< Name of the device, e.g. "TR-808".
    std::string shortName;      ///< Short name shown on the track, e.g. "808".
    std::vector<Sound> sounds;  ///< Sounds, in note order.
    bool user = false;          ///< One the user saved (in the prefs folder), not a deployed pack.
    std::string category;       ///< What the picker files it under: "DRUM MACHINES", "KICKS"...
    bool library = false;       ///< A collection of one kind of sound, not a kit to lay out whole.
};

/// @brief One sound of a machine, as a custom pack is made of them.
struct SoundPick {
    int machine = -1;   ///< Index into @ref SamplePacks::machines.
    int sound = -1;     ///< Index into that machine's sounds.
};

/// @brief Loads the machine/sound catalog from the deployed packs directory.
///
/// Scans packs/&lt;machine&gt;/&lt;machine&gt;.sfz and reads the sidecar &lt;machine&gt;.sounds
/// (lines "note\tname\tvariations"), then the short names and colours from the `<twonk>` XML
/// block in the SFZ's leading // comments (samples/tools/build_packs.py writes it):
///
///     // <twonk version="1" name="TR-808" short="808">
///     //   <track backdrop="#2B2926" off="#3D3A35" offalt="#4B4740" on="#D9381E" playhead="#FFFFFF"
///     //          mark="#FFFFFF" header="#D9381E" headertext="#FFFFFF" accent="#D9381E"/>
///     //   <sound note="36" short="BD" on="#D9381E"/>
///     // </twonk>
///
/// `<twonk category="KICKS" library="1">` files the pack in the picker and says it is a collection, and
/// a `<sound group="MINIMAL">` files the sound (samples/tools/import_fl.py writes these).
///
/// `<sound tab="1">` marks what a kit tab starts with, in a kit with more than a tab needs
/// (samples/tools/import_vintage.py); without any it lays out whole.
///
/// A `<sound>` overrides any of the `<track>` colours for that sound. In comments, so every SFZ player
/// ignores it. Used by the App to drive the tracks and by the UI.
class SamplePacks {
public:
    /// @brief Scan @p packsDir for machines and their sounds, then @p userDir for the user's own
    ///        packs, which follow the deployed ones (each set sorted by name).
    void load(const std::string& packsDir, const std::string& userDir = std::string());

    /// @brief Save @p picks as a new pack of the user's, named @p title, in @p userDir, and add
    ///        it at the end of @ref machines (so no machine already chosen changes index).
    ///
    /// The pack is self-contained: each sound's regions are copied out of its machine's SFZ,
    /// on a note of its own (its own if free), with its samples copied beside it. It has the
    /// same `<twonk>` block, `<control>` and `<global>` as a built pack, so a track plays it like
    /// any other machine. @return the new machine's index, or -1 with @p error set.
    int saveUserPack(const std::string& userDir, const std::string& title, const std::vector<SoundPick>& picks,
                     std::string& error);

    /// @brief The machines under @p from are read from their copy under @p to, where there is one:
    ///        the drive they are on went, or came back. No index changes.
    void follow(const std::string& from, const std::string& to);

    /// @brief Add the user's packs in @p userDir that are not listed yet, at the end. @return how many.
    int addUserPacks(const std::string& userDir);

    /// @brief All machines found, sorted by name (empty if the packs are not deployed).
    const std::vector<Machine>& machines() const { return machineList; }

    /// @brief The categories that have machines, in the order to show them.
    std::vector<std::string> categories() const;

    /// @brief The sounds of @p machine a kit tab starts with: those marked for it, or all of a kit's;
    ///        of a library, eight, from as many of its groups as there are.
    std::vector<int> tabSounds(int machine) const;

    /// @brief Whether any machine was found.
    bool empty() const { return machineList.empty(); }

    /// @brief The WAV a sound is at its loudest, "" when there is none (its drive went).
    std::string sampleOf(int machine, int sound) const;

    /// @brief Clamp a machine index to a valid range (or -1 when empty).
    int clampMachine(int machine) const;

    /// @brief Clamp a sound index within a machine (or -1 when the machine has none).
    int clampSound(int machine, int sound) const;

    /// @brief Number of sounds in a machine, or 0.
    int soundCount(int machine) const;

    /// @brief Index of the machine with id @p name, or -1.
    int findMachine(const std::string& name) const;

    /// @brief Index of the sound called @p name in a machine, or -1.
    int findSound(int machine, const std::string& name) const;

private:
    /// @brief Read the machine in directory @p dir (`<id>/<id>.sfz` and .sounds). @return whether it had any sounds.
    static bool readMachine(const std::string& dir, Machine& machine);
    std::vector<Machine> machineList;  ///< Loaded machines.
};
