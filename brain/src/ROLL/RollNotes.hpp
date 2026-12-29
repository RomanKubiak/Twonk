#pragma once

#include "LOOP/Looper.hpp"
#include "NoteLinks.hpp"
#include "SynthPlayer.hpp"

#include <array>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

class Engine;
class MidiHub;
class Parameters;
class SamplePacks;

/// @file RollNotes.hpp
/// @brief Where the piano roll's notes go, with the events and the sounds linked to them.

/// @brief The rolls' output: each voice's MIDI OUT for the notes, NoteLinks for the parameters they hold, the engine's
///        NoteSampler for their sounds. It also finds the audio of a linked sound, for playing and for drawing. UI thread only.
class RollNotes final : public SynthPlayer::Out {
public:
    /// @param engine its NoteSampler plays the sounds, its looper has the loops.
    /// @param params the voices' MIDI OUT settings, and what the notes hold.
    /// @param hub where the notes are sent.
    /// @param packs where a pack's sounds are found. None of the four is owned.
    /// @param heardIn seconds until audio frame @p frame is heard.
    RollNotes(Engine& engine, Parameters& params, MidiHub& hub, SamplePacks& packs, std::function<double(std::uint64_t)> heardIn)
        : links(params), engine(engine), params(params), hub(hub), packs(packs), heardIn(std::move(heardIn)) {}

    /// @brief The note on the voice's MIDI OUT, timed. Where it went is kept for its @ref off.
    void on(int voice, int note, int velocity, std::uint64_t frame) override;
    /// @brief Its end, to where its start went, though the voice may play elsewhere by now.
    void off(int voice, int note, std::uint64_t frame) override;
    /// @brief Its events held and its sound started. A MIDI event goes out half a millisecond before the note.
    void begin(int voice, const SynthPattern::Note& note, std::uint64_t key, std::uint64_t frame) override;
    /// @brief Its events given back, a bend to the middle and a pressure to 0; its sound let go, but for one on toggle.
    void end(int voice, std::uint64_t key, std::uint64_t frame) override;

    void frame(const SynthPlayer& player);     ///< @brief Every frame, after the pump.
    void stopped();                            ///< @brief The transport stopped, or a session comes: every sound ends, every parameter goes back.

    /// @brief The audio of a linked sound, read when it is first asked for; null: it is not there.
    Looper::LoopPtr audio(const SynthPattern::Sound& s);
    /// @brief Hear @p s on the note @p pitch while @p down, from the screen.
    void preview(const SynthPattern::Sound& s, int pitch, int velocity, bool down);
    /// @brief The voice's MIDI OUT: a MidiHub destination.
    int destination(int voice) const;

    NoteLinks links;   ///< the parameters the notes hold

private:
    void midi(int voice, const std::string& what, float value, std::uint64_t frame);
    bool startSound(const SynthPattern::Sound& s, int pitch, int velocity, std::uint64_t key, std::uint64_t frame);
    double delay(std::uint64_t frame) const { return frame == 0 ? 0.0 : heardIn(frame); }

    Engine& engine;
    Parameters& params;
    MidiHub& hub;
    SamplePacks& packs;
    std::function<double(std::uint64_t)> heardIn;
    std::map<std::pair<int, int>, std::pair<int, int>> routes;     ///< (voice, note) sounding -> destination, channel
    struct Toggled { int voice; SynthPattern::Sound sound; std::uint64_t key; };
    std::vector<Toggled> toggled;                                  ///< running until their next note
    struct Rests { std::uint64_t key; std::string what; };
    std::vector<Rests> rests;                                      ///< a bend or a pressure to take back at its note's end
    std::map<std::string, Looper::LoopPtr> samples;                ///< the packs' sounds, by their file
    unsigned samplesRate = 0;
    std::map<std::string, std::string> files;                      ///< "bank/sound" -> its file, looked up once
};
