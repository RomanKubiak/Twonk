#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// @file SynthPattern.hpp
/// @brief Notes on a piano roll for one odyssey voice.

/// @brief A roll of notes: pitch, position and length, rather than a step grid.
///
/// The odyssey voices are melodic and duophonic, so the sampler's one-hit-per-step grid
/// does not fit them: a note needs a pitch and a length, and two can sound at once. The
/// time base is the same as a @ref Track though - a step count and a clock division - so a
/// roll stays in step with the rest of the session and can drift against it the same way.
///
/// One pitch row holds no overlapping notes, which keeps editing unambiguous: a tap either
/// lands on a note or on empty space.
class SynthPattern {
public:
    static constexpr int maxSteps = 64;    ///< Longest roll, matching Track::maxSteps.
    static constexpr int maxNotes = 192;   ///< Most notes in one roll.
    static constexpr int lowestPitch = 24; ///< C1, the bottom of the roll.
    static constexpr int highestPitch = 108;  ///< C8, the top.

    /// @brief One note.
    struct Note {
        std::uint8_t pitch = 60;     ///< MIDI note number it starts on.
        std::uint8_t velocity = 100; ///< MIDI velocity, 1..127.
        std::uint8_t start = 0;      ///< First step it sounds on.
        std::uint8_t length = 1;     ///< How many steps it lasts.

        /// @brief A drawn pitch line: one value per step, in semitones (60.0 is C4).
        ///
        /// Empty for an ordinary note, which holds @ref pitch throughout. Values are
        /// kept as written, so a line drawn with snapping off stays between the
        /// semitones - the roll remembers that even though the board cannot play it
        /// yet.
        std::vector<float> glide;

        /// @brief One past the last step the note covers (may run past the roll's end).
        int end() const { return start + length; }

        /// @brief Whether the note's pitch moves.
        bool glides() const { return !glide.empty(); }

        /// @brief The pitch in semitones at @p step, which is absolute, not note-relative.
        float pitchAt(int step) const;
    };

    /// @brief A clock division, as @ref Track defines them.
    struct Division {
        const char* label;
        int ticksPerStep;
    };
    /// @brief The selectable divisions, the same set a @ref Track offers.
    static constexpr std::array<Division, 6> divisions{{
        {"1/32", 3}, {"1/16T", 4}, {"1/16", 6}, {"1/8T", 8}, {"1/8", 12}, {"1/4", 24},
    }};
    static constexpr int defaultDivision = 2;   ///< "1/16".

    const std::vector<Note>& notes() const { return noteList; }  ///< @brief The notes.

    int length() const { return stepCount; }     ///< @brief Roll length in steps.
    void setLength(int steps);                   ///< @brief Set the length, clamped to [1, maxSteps].

    int division() const { return divisionIndex; }   ///< @brief Index into @ref divisions.
    void setDivision(int index);                     ///< @brief Set the division by index.
    int ticksPerStep() const { return divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep; }
    const char* divisionLabel() const { return divisions[static_cast<std::size_t>(divisionIndex)].label; }

    /// @brief Index of the note covering @p step on @p pitch, or -1.
    int findAt(int step, int pitch) const;

    /// @brief Add a note, trimming or replacing whatever it would overlap on its row.
    /// @return the new note's index, or -1 if the roll is full or the pitch is out of range.
    int add(int step, int pitch, int length, int velocity);

    /// @brief Add a note whose pitch follows a drawn line.
    ///
    /// @param step first step it sounds on.
    /// @param pitches one pitch per step, in semitones; its size is the note's length.
    /// @param velocity MIDI velocity.
    /// @param clearOverlap true to remove whatever it crosses (mono), false to leave it
    ///        in place so the two sound together, which is what duophony wants.
    /// @return the new note's index, or -1 if it would not fit.
    int addGlide(int step, const std::vector<float>& pitches, int velocity, bool clearOverlap);

    /// @brief Remove the note at @p index.
    void removeAt(int index);

    /// @brief Remove the note covering @p step on @p pitch, if there is one.
    /// @return @c true if one was removed.
    bool removeAt(int step, int pitch);

    /// @brief Set a note's length, clamped to at least one step.
    void setNoteLength(int index, int length);

    /// @brief Set a note's velocity, clamped to 1..127.
    void setNoteVelocity(int index, int velocity);

    void clear() { noteList.clear(); }            ///< @brief Remove every note.

    /// @brief Indices of the notes sounding on @p step, lowest pitch first.
    /// @param step step within the roll.
    /// @param[out] out receives the indices; cleared first.
    void soundingAt(int step, std::vector<int>& out) const;

    /// @brief Whether the board would actually sound a note, given the duophonic rule.
    ///
    /// A voice gives VCO1 the lowest held key and VCO2 the highest, so with three or more
    /// notes down the ones in the middle are silent. The editor draws those differently
    /// rather than pretending they play.
    /// @param index the note to ask about.
    /// @param step the step to judge it on.
    bool audibleAt(int index, int step) const;

private:
    std::vector<Note> noteList;
    int stepCount = 16;
    int divisionIndex = defaultDivision;
};
