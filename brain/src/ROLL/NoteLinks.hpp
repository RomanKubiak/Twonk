#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class Parameters;

/// @file NoteLinks.hpp
/// @brief Parameters held at a value while a note of the piano roll sounds.

/// @brief A note takes a parameter when it starts and gives it back at its end: to the note that has it besides, the latest
///        first, else to where it stood. One turned by hand meanwhile stays where the hand put it.
///
/// The notes are known a little ahead of the audio (SynthPlayer::pump), so what they do is kept until its frame comes.
/// UI thread only.
class NoteLinks {
public:
    /// @brief Over @p params (not owned), whose values it moves.
    explicit NoteLinks(Parameters& params) : params(params) {}
    /// @brief From @p frame on @p param is at @p value (0..1 of its range) for the note @p key.
    void hold(std::uint64_t key, const std::string& param, float value, std::uint64_t frame);
    void letGo(std::uint64_t key, std::uint64_t frame);   ///< @brief 0: now.
    void run(std::uint64_t now);                          ///< @brief What is due by @p now, every frame.
    void clear();                                         ///< @brief Everything given back at once.
    /// @brief Where @p param stands but for the notes that hold it; none: no note does. For the session.
    std::optional<float> standing(const std::string& param) const;

private:
    struct Due { std::uint64_t frame, key; std::string param; float value; bool take; };
    struct Claim { std::uint64_t key; float value; };
    struct Held { std::string param; float was, wrote; std::vector<Claim> claims; };
    void take(const Due& d);
    void give(std::uint64_t key);
    Parameters& params;
    std::vector<Due> due;
    std::vector<Held> held;
};
