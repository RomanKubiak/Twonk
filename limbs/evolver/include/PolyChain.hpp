/// @file
/// @brief Taking a place in an Evolver poly chain.
#pragma once

#include <cstdint>

namespace evolver {

/// @brief What a unit does with the MIDI it receives, as the hardware's
///        global Poly Chain parameter sets it.
///
/// The numbering is the hardware's (global parameter 9), so a chain can be
/// described the same way on both sides of it.
enum class ChainMode : std::uint8_t {
    normal = 0,     ///< ordinary MIDI; the out jack is just a second out
    echoAll = 1,    ///< all MIDI control data is passed to the out jack
    echoNotes = 2,  ///< only note data is passed on
};

/// @brief Where this unit sits in the chain and which notes are therefore its.
///
/// A real chain works by each unit playing what it can and passing the rest
/// down the wire, so a unit never has to know the whole picture. This board is
/// not one unit but several, and it is usually at the end of the chain, so it
/// does have to know: the hardware Evolver upstream takes the first voice and
/// this takes the rest.
///
/// @note The assignment rule here is this engine's own, not something read off
///       the hardware. It has to be checked against a real chain before it can
///       be trusted; see the README.
class PolyChain {
public:
    /// @brief Describe the chain.
    /// @param unitsAhead how many voices the units upstream take, hardware
    ///        Evolvers included.
    /// @param localVoices how many voices this board provides.
    void configure(int unitsAhead, int localVoices);

    /// @brief Decide where a note-on goes.
    /// @param note MIDI note number.
    /// @param velocity MIDI velocity, 1 - 127.
    /// @return the local voice to play it, or -1 when it belongs upstream.
    int assign(std::uint8_t note, std::uint8_t velocity);

    /// @brief Find the voice holding a note.
    /// @param note MIDI note number.
    /// @return the local voice, or -1 if this board is not playing it.
    int release(std::uint8_t note);

    /// @brief Forget every held note, as an all-notes-off does.
    void reset();

    /// @brief Whether a message should be passed to the MIDI out jack.
    /// @param status the message's status byte.
    /// @param mode the chain mode this unit is set to.
    /// @return true if the message should be echoed downstream.
    static bool echoes(std::uint8_t status, ChainMode mode);

private:
    static constexpr int maxVoices = 16;

    int ahead = 1;              ///< voices taken by whatever is upstream
    int local = 4;              ///< voices this board has
    int nextVoice = 0;          ///< round-robin cursor
    std::uint8_t held[maxVoices] = {};   ///< note per local voice, 0 when free
    int counted = 0;            ///< notes seen since the last reset
};

}  // namespace evolver
