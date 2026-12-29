#pragma once

/// @file LinkWatch.hpp
/// @brief Decides when an open MIDI link to the odyssey board has died.

/// @brief Notices a board that has gone away while its port still looks open.
///
/// Sending to an ALSA port whose subscriber has vanished does not fail, so a replugged
/// board leaves the link "open" and silently connected to nothing. Two things give it
/// away: the port we opened no longer being listed, and the board's 10 Hz telemetry
/// stopping. The second also catches a board that came back under the same ALSA client
/// number, where the port name alone looks unchanged but the subscription is gone.
/// The silence rule only arms once telemetry has been heard, so firmware that sends
/// none is never dropped for it.
class LinkWatch {
public:
    /// @brief How often the port list is worth checking.
    static constexpr double portCheckSeconds = 1.0;
    /// @brief Telemetry gap, after some has arrived, that counts as a dead link.
    static constexpr double silenceSeconds = 1.5;

    /// @brief Start watching a link that has just opened.
    /// @param nowSeconds Monotonic time.
    void reset(double nowSeconds)
    {
        lastHeard = nowSeconds;
        lastPortCheck = nowSeconds;
        heardSinceOpen = false;
    }

    /// @brief Record that telemetry arrived.
    /// @param nowSeconds Monotonic time.
    void heard(double nowSeconds)
    {
        lastHeard = nowSeconds;
        heardSinceOpen = true;
    }

    /// @brief Whether to look at the port list now; paces the check to @ref portCheckSeconds.
    /// @param nowSeconds Monotonic time.
    /// @return @c true at most once per @ref portCheckSeconds.
    bool portCheckDue(double nowSeconds)
    {
        if (nowSeconds - lastPortCheck < portCheckSeconds) return false;
        lastPortCheck = nowSeconds;
        return true;
    }

    /// @brief Whether a board that was talking has gone quiet for too long.
    /// @param nowSeconds Monotonic time.
    /// @return @c true once telemetry has been heard and then stopped for @ref silenceSeconds.
    /// @note Check this after draining the input, so a stalled frame does not read as silence.
    bool silent(double nowSeconds) const
    {
        return heardSinceOpen && nowSeconds - lastHeard > silenceSeconds;
    }

private:
    double lastHeard = 0.0;      ///< when telemetry last arrived
    double lastPortCheck = 0.0;  ///< when the port list was last looked at
    bool heardSinceOpen = false; ///< whether this link has carried telemetry at all
};
