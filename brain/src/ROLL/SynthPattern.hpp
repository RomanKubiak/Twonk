#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

/// @file SynthPattern.hpp
/// @brief Notes on a piano roll for one odyssey voice.

/// @brief A roll of notes: pitch, position and length, rather than a step grid.
///
/// The time base is the same as a @ref Track - a step count and a clock division - so a roll stays in step with the
/// rest of the session. A note need not lie on a step: its place and its length are counted in @ref fine parts of one.
///
/// One pitch row holds no overlapping notes, which keeps editing unambiguous: a tap either
/// lands on a note or on empty space.
class SynthPattern {
public:
    static constexpr int maxSteps = 256;   ///< Longest roll: sixteen bars of sixteenths.
    static constexpr int maxNotes = 1024;  ///< Most notes in one roll.
    static constexpr int lowestPitch = 24; ///< C1, the bottom of the roll.
    static constexpr int highestPitch = 108;  ///< C8, the top.
    static constexpr int fine = 96;        ///< Parts of a step.
    static constexpr int shortest = 4;     ///< The least a note lasts, in those.

    /// @brief Something held at a value while a note sounds: a parameter by its id, or a MIDI message to where the notes
    ///        go - "midi:bend", "midi:pressure", "midi:cc74".
    struct Event {
        std::string target;          ///< the parameter's id, or "midi:..."
        float value = 0.5f;          ///< 0..1 of its range
        bool operator==(const Event& o) const { return target == o.target && value == o.value; }   ///< the same target and value
    };

    /// @brief A sound started by the note: a loop of a LOOP rack, or a sound of a sample pack.
    struct Sound {
        /// @brief Where the audio is: nowhere, in a LOOP rack, in a sample pack.
        enum Source : int { none, loop, pack };
        /// @brief How long it plays: while the note lasts; to its own end; until the next note with the same sound.
        enum Mode : int { gate, oneShot, toggle, modes };
        int source = none;           ///< a @ref Source
        int rack = 0;                ///< the LOOP rack it is in, and whose mixer strip it goes through (a pack's: the strip)
        int index = 0;               ///< the loop's place in its rack
        std::string bank, name;      ///< the pack's id; the loop's or the sound's name
        int mode = gate;             ///< a @ref Mode
        bool sync = true;            ///< a loop: as fast as makes it last its beats
        bool around = true;          ///< from its end back to its start
        bool keys = false;           ///< the pitch follows the note, from C4
        bool alone = false;          ///< the note itself is not played, only this
        float attack = 0.002f, decay = 0.2f, sustain = 1.0f, release = 0.05f;   ///< seconds, and 0..1
        float level = 1.0f, start = 0.0f;   ///< a factor, times the velocity; where in the sound it begins, 0..1
        int tune = 0;                ///< semitones
        bool on() const { return source != none; }   ///< there is one
        /// @brief The same audio, however it is played.
        bool same(const Sound& o) const { return source == o.source && rack == o.rack && index == o.index && bank == o.bank && name == o.name; }
        /// @brief The same audio played the same way.
        bool operator==(const Sound& o) const
        {
            return same(o) && mode == o.mode && sync == o.sync && around == o.around && keys == o.keys && alone == o.alone && attack == o.attack && decay == o.decay &&
                   sustain == o.sustain && release == o.release && level == o.level && start == o.start && tune == o.tune;
        }
    };

    /// @brief One note.
    struct Note {
        std::uint32_t id = 0;        ///< Its own as long as it lives, in this pattern.
        int pitch = 60;              ///< MIDI note number it starts on.
        int velocity = 100;          ///< MIDI velocity, 1..127.
        int at = 0;                  ///< Where it starts, in @ref fine parts of a step.
        int span = fine;             ///< How long it lasts, in the same.

        /// @brief A drawn pitch line: one value per step from its start, in semitones (60.0 is C4).
        ///
        /// Empty for an ordinary note, which holds @ref pitch throughout. Values are kept as written, so a line drawn with
        /// snapping off stays between the semitones - the roll remembers that even though the board cannot play it yet.
        std::vector<float> glide;
        std::vector<Event> events;   ///< Held while it sounds.
        Sound sound;                 ///< Started with it.

        int finish() const { return at + span; }                     ///< @brief Where it ends, in fine parts.
        int start() const { return (at + fine / 2) / fine; }         ///< @brief The step it is on: the nearest.
        int end() const;                                             ///< @brief One past the last step it covers.
        int length() const { return end() - start(); }               ///< @brief In whole steps.
        bool glides() const { return !glide.empty(); }               ///< @brief Whether its pitch moves.
        float pitchAt(int step) const { return pitchIn(step - start()); }   ///< @brief In semitones at a step of the roll.
        float pitchIn(int step) const;                               ///< @brief ... at a step from its own start.
        const Event* event(const std::string& target) const;         ///< null: it has none for that
        void setEvent(const std::string& target, float value);       ///< @brief Added when it has none.
        void dropEvent(const std::string& target);                   ///< if it has one
        /// @brief Alike in everything, the id too.
        bool operator==(const Note& o) const
        {
            return id == o.id && pitch == o.pitch && velocity == o.velocity && at == o.at && span == o.span && glide == o.glide && events == o.events && sound == o.sound;
        }
    };

    /// @brief A clock division, as @ref Track defines them.
    struct Division {
        const char* label;   ///< "1/16"
        int ticksPerStep;   ///< 24 a beat
    };
    /// @brief The selectable divisions, the same set a @ref Track offers.
    static constexpr std::array<Division, 6> divisions{{
        {"1/32", 3}, {"1/16T", 4}, {"1/16", 6}, {"1/8T", 8}, {"1/8", 12}, {"1/4", 24},
    }};
    static constexpr int defaultDivision = 2;   ///< "1/16".

    const std::vector<Note>& notes() const { return noteList; }  ///< @brief The notes.

    int length() const { return stepCount; }     ///< @brief Roll length in steps.
    int fineLength() const { return stepCount * fine; }   ///< the same in fine parts
    void setLength(int steps);                   ///< @brief Set the length, clamped to [1, maxSteps].
    void twice();                                ///< @brief The roll again behind itself, as far as @ref maxSteps lets it.

    int division() const { return divisionIndex; }   ///< @brief Index into @ref divisions.
    void setDivision(int index);                     ///< @brief Set the division by index.
    int ticksPerStep() const { return divisions[static_cast<std::size_t>(divisionIndex)].ticksPerStep; }   ///< transport ticks a step lasts, 24 a beat
    const char* divisionLabel() const { return divisions[static_cast<std::size_t>(divisionIndex)].label; }   ///< "1/16"

    // --- by whole steps -----------------------------------------------------------------------------------------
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

    void removeAt(int index);                    ///< @brief Remove the note at @p index.
    /// @brief Remove the note covering @p step on @p pitch, if there is one. @return whether one was removed.
    bool removeAt(int step, int pitch);
    void setNoteLength(int index, int length);   ///< @brief Set a note's length, clamped to at least one step.
    void setNoteVelocity(int index, int velocity);   ///< @brief Set a note's velocity, clamped to 1..127.
    void clear() { noteList.clear(); }           ///< @brief Remove every note.

    /// @brief Indices of the notes sounding on @p step, lowest pitch first, into @p out (cleared first).
    void soundingAt(int step, std::vector<int>& out) const;

    /// @brief Whether the board would actually sound a note, given the duophonic rule.
    ///
    /// A voice gives VCO1 the lowest held key and VCO2 the highest, so with three or more
    /// notes down the ones in the middle are silent. The editor draws those differently
    /// rather than pretending they play.
    bool audibleAt(int index, int step) const;
    bool audible(int index) const;               ///< @brief The same at the moment it starts.

    // --- by fine parts --------------------------------------------------------------------------------------------
    /// @brief The note under @p at on @p pitch, or -1; the one added last when lines cross.
    int under(int at, int pitch) const;
    int indexOf(std::uint32_t id) const;         ///< @brief -1: gone.
    const Note* find(std::uint32_t id) const;    ///< null: gone. Good until the roll is changed
    /// @brief Put @p note in as it is, its place and values made to fit; its row makes room. @return its id, 0 when it can't.
    std::uint32_t place(Note note);
    /// @brief Every note at once, as an edit of several leaves them. The ones in @p first keep their place, the others on
    ///        their rows make room: cut short, or gone.
    void replace(std::vector<Note> notes, const std::vector<std::uint32_t>& first = {});

private:
    Note fitted(Note n) const;
    std::vector<Note> noteList;
    std::uint32_t lastId = 0;
    int stepCount = 16;
    int divisionIndex = defaultDivision;
};
