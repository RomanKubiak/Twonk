#pragma once

#include "ParamInfo.hpp"
#include "Proto.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/// @file OdysseyLink.hpp
/// @brief Talks to the odyssey synth board over MIDI.

/// @brief The connection to the odyssey board: notes out, parameters out, telemetry in.
///
/// The board appears as an ordinary ALSA MIDI port, so this is RtMidi and nothing more
/// exotic. Parameters go as the SysEx message defined in the firmware's Proto.hpp, which
/// this includes rather than copies - the ids and the wire format cannot drift apart.
///
/// Everything is safe to call when the board is absent: the sends become no-ops and
/// @ref poll retries the connection now and then, so unplugging and replugging the board
/// recovers on its own.
class OdysseyLink {
public:
    /// @brief Voices the board has, each on its own MIDI channel.
    static constexpr int voiceCount = odyssey::voiceCount;

    /// @brief What the board reports about itself on the status channel.
    struct Telemetry {
        int loadPercent = 0;    ///< total DSP load, 0..100
        int voicesActive = 0;   ///< voices sounding
        int psramMb = 0;        ///< detected PSRAM, 0 means the delay is disabled
        int clockMhz = 0;       ///< clk_sys
        int voiceLoad = 0;      ///< share the voices took
        int chorusLoad = 0;     ///< share the chorus took
        int delayLoad = 0;      ///< share the BBD delay took
        int blocksPer100ms = 0; ///< 75 when the I2S clock is right
        float outputPeak = 0.0f;///< last block's peak, 0..1
        bool everSeen = false;  ///< whether any telemetry has arrived at all
    };

    OdysseyLink();
    ~OdysseyLink();
    OdysseyLink(const OdysseyLink&) = delete;
    OdysseyLink& operator=(const OdysseyLink&) = delete;

    /// @brief Look for the board and open it.
    /// @return @c true if a port was opened.
    bool open();
    void close();                                   ///< @brief Drop the connection.
    bool isOpen() const;                            ///< @brief Whether the board is connected.
    const std::string& portName() const;            ///< @brief The port we opened, or "".

    /// @brief Use these ports instead of finding the board by name; "" keeps finding it.
    ///
    /// Takes effect at once: the link closes and the next @ref poll opens the new ports.
    /// @param out port the notes and parameters go to.
    /// @param in  port the telemetry comes from.
    void choosePorts(const std::string& out, const std::string& in);

    static std::vector<std::string> outputPorts();  ///< @brief MIDI outputs there are, the app's own left out.
    static std::vector<std::string> inputPorts();   ///< @brief MIDI inputs there are, the app's own left out.

    /// @brief Drain telemetry and retry the connection if it is down. Call once per frame.
    /// @param nowSeconds Monotonic time, for pacing the retries.
    void poll(double nowSeconds);

    const Telemetry& telemetry() const;             ///< @brief The latest telemetry.

    void noteOn(int voice, int note, int velocity);  ///< @brief Press a key on @p voice.
    void noteOff(int voice, int note);               ///< @brief Release a key on @p voice.
    /// @brief Where a voice's notes go instead of the board: called with every note on (velocity
    ///        > 0) and off (0); returning true means it was dealt with and the board gets nothing.
    ///        The roll and the 1601 play through here, so this routes both to MIDI hardware.
    using NoteRoute = std::function<bool(int voice, int note, int velocity)>;
    /// @brief Set it, or take it away with an empty one. Control thread, where it is called too.
    void setNoteRoute(NoteRoute route);
    void allNotesOff();                              ///< @brief Release everything, every voice.

    /// @brief Set a parameter from a wire value.
    /// @param voice 0..voiceCount-1, or @ref odyssey::globalVoice for a global.
    /// @param param which parameter.
    /// @param raw 0..65535.
    void setParam(int voice, odyssey::Param param, std::uint16_t raw);

    /// @brief Set a parameter from a value in its own units (Hz, seconds, semitones).
    ///
    /// Scaled through the shared @ref odyssey::ParamInfo table, so the number sent is the
    /// number the board will use.
    void setParamValue(int voice, odyssey::Param param, float value);

    /// @brief Send a whole patch, parameter by parameter.
    ///
    /// Used when the board turns up, since the Core holds the patches and the board starts
    /// from its defaults.
    /// @param voice which voice.
    /// @param raws one wire value per entry of @ref odyssey::paramInfoTable; globals are
    ///        skipped unless @p voice is @ref odyssey::globalVoice.
    /// @param count how many entries @p raws holds.
    void sendPatch(int voice, const std::uint16_t* raws, std::size_t count);

private:
    /// @brief Read every pending telemetry message into @ref telemetry.
    /// @param nowSeconds Monotonic time, recorded as when the board was last heard.
    void drainTelemetry(double nowSeconds);

    struct Impl;
    std::unique_ptr<Impl> impl;
};
