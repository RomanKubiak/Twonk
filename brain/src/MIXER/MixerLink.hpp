#pragma once

#include <memory>
#include <string>

/// @file MixerLink.hpp
/// @brief The twonk mixer (the Teensy 4.1 with the 8x8 audio boards) as a second audio
///        interface: 16 channels each way, next to the one the engine plays through.

/// @brief Carries audio between the engine and the mixer's USB sound card.
///
/// The mixer runs on its own clock, the engine on the main interface's; both directions are
/// resampled (AsrcStream), so the two need no clock line. The card comes and goes as the mixer
/// is plugged: a thread of the link's own watches for it, opens it and closes it, so nothing
/// on the UI or the audio thread waits for it. Without it the inputs are silence.
class MixerLink {
public:
    static constexpr int channels = 16;   ///< Channels each way.

    MixerLink();
    ~MixerLink();
    MixerLink(const MixerLink&) = delete;
    MixerLink& operator=(const MixerLink&) = delete;

    /// @brief Whether a sound card's name is the mixer's: never the main interface.
    static bool isMixerCard(const char* name);

    /// @brief The engine's sample rate (the link opens once it is known). Any thread.
    void setEngineRate(unsigned int rate);
    /// @brief Stop and close the card (at exit, while the engine is stopped).
    void stop();

    bool linked() const;          ///< @brief The card is open and running. Any thread.
    std::string status() const;   ///< @brief How it runs, a line for CONFIG; "" when not linked. UI thread.

    /// @brief This block's @p frames of the mixer's outputs to the core (its USB 1 - 16). Audio thread.
    /// @return whether there is any (false: the channels are not there).
    bool pull(unsigned int frames);
    /// @brief Channel @p channel (0-based) of the block pulled. Audio thread.
    const float* input(int channel) const;
    /// @brief This block's @p frames for the mixer's strips 17 - 32, 16 interleaved. Audio thread.
    void push(const float* interleaved, unsigned int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
