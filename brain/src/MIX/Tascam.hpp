#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

/// @file Tascam.hpp
/// @brief The Tascam US-16x08's hardware mixer, driven through the kernel driver's ALSA controls
///        (sound/usb/mixer_us16x08.c, the controls tascam-gtk uses).

/// @brief The US-16x08's DSP: 16 channel strips (fader, pan, mute, phase, a four-band EQ and a
///        compressor), the master (fader, mute, DSP bypass, buss out), the eight line outputs'
///        routes, and the meters.
///
/// The device keeps nothing and the driver only caches what it was sent, so the whole state is
/// sent whenever the device appears (at start, or plugged in later); after that only what
/// changes. The meters are read about thirty times a second. Settings from any thread (the
/// screen's parameters); the ALSA calls happen on this class's own thread, never on the audio
/// thread.
class Tascam {
public:
    static constexpr int channels = 16;   ///< the hardware strips (the inputs)
    static constexpr int outputs = 8;     ///< the line outputs
    /// @brief A strip's controls, in the driver's units (see @ref range).
    enum Field : int {
        fader, pan, mute, phase,
        eqOn, eqLowGain, eqLowFreq, eqMidLowGain, eqMidLowFreq, eqMidLowQ, eqMidHighGain, eqMidHighFreq, eqMidHighQ,
        eqHighGain, eqHighFreq,
        compOn, compThreshold, compRatio, compAttack, compRelease, compGain,
        fieldCount
    };
    /// @brief The master's controls.
    enum Master : int { masterFader, masterMute, dspBypass, bussOut, masterCount };
    /// @brief A route of a line output: 0 the hardware mix's left, 1 its right, 2 - 9 the computer's
    ///        playback channels 1 - 8.
    static constexpr int routeCount = 10;

    /// @brief What a control takes: the lowest value, the highest and the one it starts at, in the driver's units.
    struct Range { int min, max, def; };
    static Range range(Field f);   ///< @brief The range of a strip's control.
    static Range masterRange(Master m);   ///< @brief ... and of a master's.
    static const char* fieldName(Field f);   ///< the driver's control name ("EQ Low Volume")
    static const char* fieldKey(Field f);    ///< the parameter's key ("in.N.hw.<key>")
    static const char* masterName(Master m);   ///< the driver's name for it ("Master Volume")
    static const char* routeName(int route);   ///< "MIX L", "MIX R", "PC 1" ...

    // --- the driver's units as people read them ------------------------------------------------
    static float faderDb(int v);        ///< 0..133 (127: 0 dB)
    static int faderFromDb(float db) { return db <= -59.5f ? 0 : std::clamp(static_cast<int>(std::lround(127.0f + db)), 0, 133); }   ///< dB back to 0..133; below -59.5 dB it is 0, silence
    static float eqGainDb(int v);       ///< 0..24 (12: 0 dB)
    static float eqFreqHz(Field band, int v);   ///< step @p v of a frequency, in Hz; @p band is the control: eqLowFreq, eqHighFreq, or a mid's
    static float eqQ(int v);   ///< 0..6: 0.25 to 16
    static float thresholdDb(int v);    ///< 0..32 (32: 0 dB)
    static float ratio(int v);          ///< 0..14
    static float attackMs(int v);   ///< the compressor's attack in ms
    static float releaseMs(int v);   ///< ... and its release

    Tascam();
    ~Tascam();
    Tascam(const Tascam&) = delete;
    Tascam& operator=(const Tascam&) = delete;

    /// @brief Start the thread that finds the device, sends the state and reads the meters.
    void start();
    void stop();   ///< @brief Stop that thread and wait for it.

    // --- settings, any thread ------------------------------------------------------------------
    /// @brief Set @p f of strip @p channel (0-15), clamped to its @ref range; the thread sends it.
    void set(int channel, Field f, int value);
    int get(int channel, Field f) const;   ///< @brief As set.
    void setMaster(Master m, int value);   ///< @brief The same for the master.
    int getMaster(Master m) const;   ///< @brief As set.
    /// @brief Line output @p output (0-7) plays route @p route (0-9, see @ref routeCount).
    void setRoute(int output, int route);
    int route(int output) const;   ///< @brief As set.

    // --- what the device says -------------------------------------------------------------------
    bool present() const { return connected.load(std::memory_order_relaxed); }   ///< @brief Whether the device is there.
    int cardIndex() const { return card.load(std::memory_order_relaxed); }   ///< @brief Its ALSA card number, -1 when it is not there.
    /// @brief A strip's level, 0..1 of full scale, peak since the last read; 16 and 17 the master's.
    float meter(int index) const;
    /// @brief A strip's compressor gain reduction, 0..1 (only while its compressor is on).
    float reduction(int channel) const;

    /// @brief The card's ALSA index for an id ("US16x08"), or -1. Any thread.
    static int findCard();

private:
    void run();
    bool open();
    void close();
    bool write(const char* name, int index, int value);
    void sendAll();
    void readMeters();
    /// @brief Channel @p c's HIGH band straight to the device (usbfs): the driver writes its
    ///        frequency without the 0x20 the unit wants, putting the shelf at 20 - 900 Hz.
    void sendHighBand(int c);
    void openUsb();
    int usbFd = -1;   ///< the device's /dev/bus/usb node, for the HIGH band

    std::array<std::array<std::atomic<int>, fieldCount>, channels> strip;
    std::array<std::array<std::atomic<bool>, fieldCount>, channels> dirty;
    std::array<std::atomic<int>, masterCount> master;
    std::array<std::atomic<bool>, masterCount> masterDirty;
    std::array<std::atomic<int>, outputs> routes;
    std::array<std::atomic<bool>, outputs> routeDirty;
    std::array<std::atomic<float>, 34> meters;
    std::atomic<bool> anyDirty{false};

    std::atomic<bool> running{false};
    std::atomic<bool> connected{false};
    std::atomic<int> card{-1};
    std::thread thread;
    void* ctl = nullptr;   ///< snd_ctl_t*
};
