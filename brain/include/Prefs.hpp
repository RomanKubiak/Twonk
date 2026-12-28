#pragma once

#include <map>
#include <string>

/// @file Prefs.hpp
/// @brief The user's settings that outlive a session: ports, folders, theme, font.

/// @brief A small key = value store, saved to a text file whenever a value changes.
///
/// Settings belong to the instrument rather than to a song, so they are kept apart from
/// session files: opening a session never changes which port the synth is on. The audio
/// output and MIDI output the engine picks stay in the engine's own file.
class Prefs {
public:
    /// @brief Read @p path, if it exists, and save to it from now on.
    /// @param path File to use; empty keeps everything in memory only.
    void load(std::string path);

    /// @brief The value stored for @p key, or @p fallback when there is none.
    std::string get(const std::string& key, const std::string& fallback = std::string()) const;

    /// @brief Store @p value for @p key and save, if it changed. An empty value removes the key.
    void set(const std::string& key, const std::string& value);

    // --- the keys, in one place ---------------------------------------------------
    static constexpr const char* inputLinks = "audio.input.links";   ///< linked input pairs (bit p: 2p+1 and 2p+2; 8-15 the twonk mixer's); "" = all
    static constexpr unsigned inputLinksMixer = 1u << 16;   ///< set in it: the mixer's bits are there
    static constexpr const char* midiInput = "midi.in";          ///< control input port; "" = the virtual port
    static constexpr const char* odysseyOut = "odyssey.out";     ///< synth board output port; "" = find by name
    static constexpr const char* odysseyIn = "odyssey.in";       ///< synth board input port; "" = find by name
    static constexpr const char* evolverOut = "evolver.out";     ///< Evolver output port; "" = none
    static constexpr const char* evolverIn = "evolver.in";       ///< Evolver input port; "" = none
    static constexpr const char* sessionsDir = "sessions.dir";   ///< the media folder (sessions, loops, packs); "" = the app's data folder
    static constexpr const char* pluginsDir = "plugins.dir";     ///< plugins (not used yet)
    static constexpr const char* adcRange = "ads.range";       ///< ADS1115 full scale in volts; "" = the driver's 2.048
    static constexpr const char* headphones = "bt.headphones";             ///< the Bluetooth headphones played to, their address; "" = none
    static constexpr const char* headphonesName = "bt.headphones.name";    ///< what they call themselves
    static constexpr const char* headphonesLevel = "bt.headphones.level";  ///< 0..1; "" = 0.5
    static constexpr const char* theme = "ui.theme";             ///< "light" or "dark"
    static constexpr const char* font = "ui.font";               ///< font file name in fonts/; "" = the default
    static constexpr const char* cellsPipelined = "cells.pipelined";   ///< "a,b": cell programs run a block behind (the rest are waited for)
    static constexpr const char* stripTurn = "ui.strip.turn";    ///< how the strip's picture is turned, clockwise: "90" (default) or "270"
    static constexpr const char* stripLight = "ui.strip.light";  ///< the strip's backlight in percent; "" = as the panel starts
    static constexpr const char* stripPage = "ui.strip.page";    ///< the page the strip shows (0 MIXER, 1 DRUMS, 2 ROUTES, 3 XY PAD)
    static constexpr const char* keyNames = "ui.keys.names";     ///< "1": the music keyboards name every key
    static constexpr const char* thermalWay = "thermal.way";   ///< how the thermal camera's picture is turned, 0-7
    static constexpr const char* barBlock = "ui.bar.";         ///< + a top bar block's key: "0" hides it
    static constexpr const char* pickerSort = "ui.picker.sort";  ///< "name": the pickers list A to Z; "" = by category (the default of the lists below)
    static constexpr const char* pickerSortOf = "ui.picker.sort.";  ///< + a list's key: "name" A to Z, "group" by category; "" = pickerSort's

private:
    void save() const;

    std::string filePath;                        ///< Where values are saved; empty = nowhere.
    std::map<std::string, std::string> values;   ///< Key to value.
};
