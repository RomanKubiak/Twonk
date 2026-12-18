#pragma once

#include "LoopCapture.hpp"
#include "LoopPlayer.hpp"

#include "telepathy/Client.hpp"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cmath>

/// @file Plugin.hpp
/// @brief The session inside a host: it joins, plays what the other peers recorded in time with the
///        host's transport, and sends back the bars the host feeds it.
class TelepathyPlugin final : public juce::AudioProcessor, private juce::Timer {
public:
    TelepathyPlugin();
    ~TelepathyPlugin() override;

    /// @brief How many points a slot's waveform is drawn from.
    static constexpr int waveformPoints = 96;

    /// @brief Where to join and as whom, and what to do once in.
    ///
    /// @note Fetching and sending are not in here. A session is only a session if everyone's sound
    ///       reaches everyone: a peer that takes without giving, or sits there deaf, is a bug rather
    ///       than a setting, so both run always and neither can be switched off.
    struct Settings {
        juce::String host, user, password;
        int port = telepathy::defaultPort;
        bool lead = false;              ///< offer this host's transport as the session's tempo
        int bars = 4;
        float sessionGain = 1.0f;       ///< how loud the other peers are against what comes in
        bool passInput = true;          ///< let what comes in go out as well
    };

    /// @brief One peer's place in the session: who, what they are playing, and the say we have over it.
    ///
    /// A slot is held by a peer for as long as they are in the session, and for as long after as
    /// their last loop is still playing, so the panel does not reshuffle itself under the mouse
    /// whenever somebody comes or goes. Mute, solo and gain belong to the slot rather than to the
    /// loop in it, because a peer sends a fresh loop every few bars.
    struct Slot {
        juce::String user;                           ///< empty when the slot is free
        bool present = false;                        ///< in the session right now
        bool leader = false;                         ///< their host sets the session's tempo
        bool self = false;                            ///< this is us
        bool hasLoop = false;
        int bars = 0, beatsPerBar = 4;
        double bpm = 0.0, seconds = 0.0;
        float gain = 1.0f;
        bool muted = false, soloed = false;
        bool haveWave = false;
        std::array<float, waveformPoints> wave{};    ///< the loop's shape, 0 to 1
    };

    /// @brief The session's slots, all @ref telepathy::maxSlots of them, free ones included.
    /// @note Message thread only: the timer fills these in and the editor draws them, and both of
    ///       those are the message thread, so none of it needs a lock.
    const std::array<Slot, telepathy::maxSlots>& slots() const { return places; }

    /// @brief Mutes or unmutes the peer in a slot.
    void setSlotMuted(int slot, bool muted);

    /// @brief Solos or unsolos the peer in a slot.
    void setSlotSoloed(int slot, bool soloed);

    /// @brief Sets how loud the peer in a slot is, 0 to 1.
    void setSlotGain(int slot, float gain);

    /// @brief What it is set to; safe from the message thread.
    Settings settings() const;

    /// @brief Changes the settings, joining or leaving if that is what changed.
    void apply(const Settings& settings);

    /// @brief Joins with the settings as they are, or rejoins.
    void join();

    /// @brief Leaves the session.
    void leave();

    telepathy::Client& session() { return client; }
    LoopPlayer& player() { return playing; }
    LoopCapture& capture() { return recorder; }

    /// @brief Where the host's transport is, as the last block saw it.
    struct Host {
        double ppq = 0.0, bpm = 120.0;
        int beatsPerBar = 4;
        bool playing = false, known = false;
    };
    Host host() const;

    /// @brief What the editor should say went wrong, or is going on; "" when all is well.
    juce::String note() const;

    void prepareToPlay(double sampleRate, int blockSize) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layout) const override;
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Telepathy"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    /// @note The password is deliberately not saved: a host writes this into its project file,
    ///       which gets copied about and shared, and a session password has no business travelling
    ///       with it. Everything else is remembered.
    void getStateInformation(juce::MemoryBlock& into) override;
    void setStateInformation(const void* data, int bytes) override;

private:
    void timerCallback() override;
    /// @brief Turns a fetched loop into sound at the host's rate and hands it to the player.
    void bringIn(telepathy::Client::Fetched& got);
    /// @brief Encodes a finished take and sends it to the session.
    void sendTake();
    /// @brief Tells the session where this host's transport is, when this peer leads.
    void tellTempo();
    /// @brief Matches the slots to who is in the session and what is playing.
    void refreshSlots();
    /// @brief The slot a peer holds, taking a free one if they have none; -1 when all eight are taken.
    int slotFor(const juce::String& user);
    /// @brief Reduces a buffer to a slot's worth of peaks, scaled so the loudest point is 1.
    static void traceWave(const juce::AudioBuffer<float>& audio, int frames, std::array<float, waveformPoints>& into);

    telepathy::Client client;
    LoopPlayer playing;
    LoopCapture recorder;
    juce::AudioFormatManager formats;

    mutable juce::CriticalSection settingsLock;
    Settings kept;
    juce::String said;

    std::array<Slot, telepathy::maxSlots> places{};

    std::atomic<double> ppq{0.0}, bpm{120.0};
    std::atomic<int> beatsPerBar{4};
    std::atomic<bool> rolling{false}, haveHost{false};
    std::atomic<float> gain{1.0f};
    std::atomic<bool> through{true};

    std::uint64_t seenLoops = 0, seenTempo = 0;
    double lastToldAt = 0.0;
    bool wasPlaying = false;
    double lastBpm = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TelepathyPlugin)
};
