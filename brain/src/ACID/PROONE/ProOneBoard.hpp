#pragma once

#include <array>
#include <cstdint>

/// @file ProOneBoard.hpp
/// @brief The Sequential Circuits Pro-One's PCB 1 as a circuit simulation: what the Technical
///        Manual (TM100A, 12/81) draws on SD112 (oscillators, filter, amplifier, envelope
///        generators) and SD121 (microcomputer, keyboard, modulation, LFO), part by part, run in
///        real time by the proone cell (src/ACID/PROONE).
///
/// The ACID page's Pro-One is this board with ProOne (ProOne.hpp) in the 8021's place: that has the panel, the keys, the
/// arpeggiator's latch, both sequencers and the clock from the transport, and tells the board what to play
/// (@ref p1::Keys). The board follows the service manual, so that the things the
/// schematic implies come out by themselves rather than being put in:
///
/// - **Pots are loaded.** Every panel pot is a 100K divider feeding a summing resistor, so its
///   law bends. That is where the manual's own figures come from: FILTER KEYBOARD AMOUNT tracks
///   at 8, not 10 (R1191 into R1173 75K); the filter goes supersonic at CUTOFF 7 (R1188 into
///   R1171); a pulse is square between 5 and 6 (R165 into R169). See @ref pot.
/// - **The CV summers** (U102/U103 pin 15, 100K = 1 V/octave): FREQUENCY is 1.25 octaves; OSC
///   B's knob is a rheostat in NORMAL and a divider to -15 V in LO FREQ (R141, S116), which is
///   why LO FREQ does nothing at 10 and drops 5.4 octaves at 0; the PITCH wheel has a diode
///   deadband (D101/D102); MASTER TUNE is +/-1.9 semitones (R126 4.7M).
/// - **The keyboard is a 6-bit DAC** (U112 AD558, 1/12 V a step, key + 12, then the 1 V
///   subtracter): 64 notes and no more.
/// - **GLIDE is an OTA slewing a capacitor** (U109 CA3280, C141): a constant rate, so a longer
///   interval takes longer, with the knob's bunched law (R1139 across R1165). AUTO is C149
///   pulling the current source full on for about 30 ms after each new gate.
/// - **The oscillators are CEM 3340s**: sawtooth 0..10 V, triangle 0..5 V, pulse; summed as
///   drawn (OSC A through R172/R171 into a follower, unipolar; OSC B and the LFO through the
///   differential summer, whose gain rises from 2 to 3.2 when TRIANGLE is switched in). SYNC
///   resets OSC A on OSC B's sawtooth edge (Q101).
/// - **The mixer feeds the filter's first cell directly** (R1147 150K, R1148 120K, R1152 220K
///   into a 100K stage), DC and all: OSC A's sawtooth sits 3 V above ground and moves the
///   filter's operating point with it.
/// - **The filter is a CEM 3320**, four current-in gain cells. A cell's input is a diode: it
///   cannot take less than no current, so each stage slews freely one way and is limited the
///   other (the 3320's "predominantly second harmonic"), and its buffer swings 12 V p-p. The
///   resonance cell is a plain differential pair behind R1162/R1163: it limits, which is what
///   sets the level the filter sings at and takes the resonance away from loud signals.
/// - **The filter buffer has a gain of 3.4** (U110, R1144/R1146) and feeds the final VCA (U109
///   CA3280 with its linearizing diodes, R1141 68K) through 20K: the VCA runs out of diode
///   current at about +/-4.3 V there, so one oscillator with its MIXER knob past 6 or so is
///   already rounding off in the VCA, before the filter gives up. The envelope reaches it as a
///   current through Q104 and R1143; VOLUME turns the envelope down, not the audio.
/// - **The envelopes are CEM 3310s**: RC curves (R 24K, C 0.039 uF, times exp(-Vc/Vt)), the
///   attack aimed above the 5 V peak, a trigger needed to start one.
/// - **NOISE/EXT goes through a microphone preamp with a gain of 214** (U108): line level in
///   AUDIO IN clips unless the knob is nearly down.
///
/// Not from the schematic (the manual gives no figure, or the part is a trim): the absolute
/// tuning (the OFFSET trims, set as paragraph 5-2 says: A-440 on key A2 with OCTAVE 1), the
/// noise transistor's level, the 3310's attack asymptote (6.5 V), the resonance cell's curve
/// (set so that oscillation starts between 5 and 6 as paragraph 1-7 has it), and the wheels'
/// travel. The 8021's program is not disclosed; @ref Micro does what paragraphs 1-2 and 2-10 to
/// 2-14 say it does.
///
/// It runs oversampled (192 kHz at a 48 kHz rate): the oscillators band-limited, OSC B's
/// modulation of OSC A, the pulse widths and the filter at that rate.

namespace p1 {

/// @brief The front panel: a knob 0..1 (0..10 on the dial), a switch its position.
struct Panel {
    /// A source's ROUTE switch.
    enum Route { wheel, direct };
    /// A destination's switch: WHEEL, off, DIRECT.
    enum Dest { toWheel, off, toDirect };
    /// The ARPEGGIATE switch.
    enum Arp { arpOff, arpUp, arpUpDown };

    // MODULATION
    /// The three sources' amounts: FIL ENV, OSC B, LFO.
    float modEnv = 0.0f, modOscB = 0.0f, modLfo = 0.0f;
    /// Their ROUTE switches (Route).
    int routeEnv = direct, routeOscB = direct, routeLfo = wheel;
    /// Which bus each destination takes (Dest).
    int destAFreq = off, destAPw = off, destBFreq = off, destBPw = off, destFilter = off;
    // OSCILLATOR A
    /// FREQUENCY.
    float aFreq = 0.0f;
    /// OCTAVE, 0..3: octaves up from the lowest.
    int aOctave = 1;
    /// The waves, summed.
    bool aSaw = true, aPulse = false;
    /// PULSE WIDTH; square between 0.5 and 0.6.
    float aPw = 0.62f;
    /// SYNC: OSC A begins again with each cycle of OSC B.
    bool aSync = false;
    // OSCILLATOR B
    /// FREQUENCY.
    float bFreq = 0.0f;
    /// OCTAVE, 0..3: octaves up from the lowest.
    int bOctave = 1;
    /// The waves, summed.
    bool bSaw = true, bTri = false, bPulse = false;
    /// PULSE WIDTH.
    float bPw = 0.62f;
    /// LO FREQ, and KYBD: off, the keys do not move it.
    bool bLoFreq = false, bKybd = true;
    // LFO/CLOCK
    /// FREQUENCY, up to 30 Hz.
    float lfoFreq = 0.6f;
    /// The waves, summed.
    bool lfoSaw = false, lfoTri = true, lfoPulse = false;
    // MODE, ARPEGGIATE
    /// RETRIG: the newest key plays, each with a trigger. REPEAT: the clock gates. DRONE: the gate held on.
    bool retrig = false, repeat = false, drone = false;
    int arp = arpOff;   ///< an Arp
    // MIXER
    /// The MIXER's knobs; the last is NOISE / EXT.
    float mixA = 0.5f, mixB = 0.0f, mixNoise = 0.0f;
    bool ext = false;   ///< A plug in AUDIO IN: the knob takes the input instead of the noise.
    // GLIDE
    /// RATE.
    float glide = 0.0f;
    /// AUTO: full speed for about 30 ms after a new gate, so only keys held over one another glide.
    bool glideAuto = false;
    // FILTER
    /// CUTOFF, RESONANCE, ENVELOPE AMOUNT, KEYBOARD AMOUNT.
    float cutoff = 0.5f, resonance = 0.0f, filterEnv = 0.4f, filterKybd = 0.8f;
    /// The filter's ADSR.
    float fAttack = 0.0f, fDecay = 0.5f, fSustain = 0.3f, fRelease = 0.3f;
    // AMPLIFIER
    /// The amplifier's ADSR.
    float aAttack = 0.0f, aDecay = 0.5f, aSustain = 1.0f, aRelease = 0.3f;
    /// MASTER TUNE (0.5 the middle) and VOLUME.
    float masterTune = 0.5f, volume = 0.8f;
    // the wheels
    float pitchWheel = 0.0f;   ///< -1..1, sprung to the middle.
    float modWheel = 0.0f;     ///< 0..1.

    // the mods of tellun.com/proone
    /// What the LFO gives: its waves, the same upside down, or a random level each cycle.
    enum Lfo { lfoNormal, lfoInverted, lfoSampleHold };
    /// The noise's colour.
    enum Noise { white, pink, red };
    float aTri = 0.0f;                 ///< OSC A's sawtooth mixed toward its triangle.
    /// A Noise, and a Lfo.
    int noise = white, lfoSource = lfoNormal;
    int destRes = off;                 ///< RESONANCE as a destination.
    bool envInvert = false;            ///< The filter's envelope upside down, to the filter and the busses.
    // how it is set up
    bool centred = false;              ///< The OFFSET trims set with FREQUENCY at 5 (it then tunes both ways), not at 0.
    bool rest = false;                 ///< With the amplifier shut, leave out the work nobody hears.
};

/// @brief Who plays the board in place of its 8021: asked once a sample.
class Keys {
public:
    /// @brief What is played at this sample.
    struct Now {
        /// The DAC's volts (a twelfth a semitone, 0 at MIDI 23), OSC A's and OSC B's.
        float a = 0.0f, b = 0.0f;
        /// The gate, and a trigger on this sample (it counts only with the gate).
        bool gate = false, trigger = false;
        bool restart = false;          ///< Q102: the LFO begins its cycle again.
    };
    virtual ~Keys() = default;
    virtual Now tick(bool clockHigh) = 0;   ///< @p clockHigh the LFO's square.
};

/// @brief What a 100K panel pot at @p k (0..1), across a stiff @p volts, pushes through a summing
///        resistor of @p ohms into a virtual ground, as volts across 100K (so 1.0 is one octave
///        at an oscillator's summing node): the wiper's own resistance, k(1-k)100K, is in series.
float pot(float k, float volts, float ohms);

/// @brief The 8021 as paragraphs 1-2 and 2-10 to 2-14 describe it: the keys held, which one
///        plays, its number to the DAC, GATE and TRIGGER; ARPEGGIATE on the LFO's clock.
class Micro {
public:
    static constexpr int codes = 64;        ///< The DAC's six bits.
    static constexpr int midiOfCode0 = 23;  ///< Key C0 is number 1, sent as 13: MIDI 36 with OCTAVE 1 at A-440.

    /// @brief No key held, everything as at power on.
    void reset();
    /// @brief A MIDI note pressed or let go; out of the DAC's range it is brought in by octaves.
    void key(int midiNote, bool down);
    void allOff();   ///< every key let go
    /// @brief One sample: the mode switches and the clock (the LFO's square). True on the sample
    ///        a TRIGGER goes out.
    bool tick(const Panel& p, bool clockHigh);
    int dac() const { return code; }   ///< the code of the key playing, 0..63: semitones from @ref midiOfCode0
    /// @brief GATE as the envelope generators get it: after REPEAT/EXT (S129) and DRONE (S130).
    bool gate() const { return finalGate; }
    /// @brief True once when the arpeggiator's first key goes down: Q102 resets the LFO, and the
    ///        next tick with the clock high is its first step.
    bool takeClockSync();

private:
    int lowest() const;
    int nextArp(bool upDown);

    std::uint64_t held = 0;                 ///< A bit per DAC code.
    std::array<std::uint8_t, 16> order{};   ///< The keys in the order pressed, the newest last.
    int depth = 0;
    int code = 13 + 24;
    bool gateOut = false, finalGate = false, clockWas = false, pendingTrigger = false, clockSync = false;
    bool arpWas = false, arpDown = false, arpRunning = false, droneWas = false;
    int arpAt = -1;
};

/// @brief What the knobs come to, worked out once a block.
struct Derived {
    /// Octaves from 440 Hz at the summing nodes, without the keyboard and the modulation; OSC B's KYBD, 1 or 0.
    float aBase = 0, bBase = 0, bKybd = 0;
    /// Volts at the PW MOD pins, unmodulated: 0..5 for 0..100 %.
    float aPw = 0, bPw = 0;
    /// OSC A's summer: the sawtooth's gain, the pulse's low level and its swing (volts).
    float aSaw = 0, aPulseLow = 0, aPulseSwing = 0;
    /// OSC B's summer: its waves' gains and the volts added.
    float bSaw = 0, bPulse = 0, bTri = 0, bOffset = 0;
    /// The LFO's, the same.
    float lSaw = 0, lPulse = 0, lTri = 0, lOffset = 0;
    /// Into the filter's first cell, as gains; the noise's is fixed, its knob is before the preamp.
    float mixA = 0, mixB = 0, mixNoise = 0;
    /// The busses' gains, DIRECT's then WHEEL's, for each source.
    float dirEnv = 0, dirB = 0, dirLfo = 0, whEnv = 0, whB = 0, whLfo = 0;
    /// Volts at the 3320's pin 12 (more lowers the cutoff): CUTOFF's, and per volt of keyboard and of envelope.
    float cutBase = 0, cutKybd = 0, cutEnv = 0;
    /// The loop gain (4 sings), and the share of the full current that gives it.
    float resonance = 0, resAt = 0;
    /// The filter's envelope, then the amplifier's: attack, decay and release as shares of the way a sample,
    /// sustain in volts.
    float fa = 0, fd = 0, fr = 0, fs = 0, aa = 0, ad = 0, ar = 0, as = 0;
    /// Volts at Q105's base (the second; the first is not used).
    float glideAmps = 0, glideVb = 0;
    float lfoInc = 0;   ///< cycles a sample
    float volume = 0;   ///< 0..1, on the amplifier's envelope
};
/// @brief ... from the panel.
Derived derived(const Panel& p, float sampleRate);

/// @brief The board. Not copyable in spirit: one per cell.
class Board {
public:
    Board();
    /// @brief Clears everything: capacitors empty, the oscillators at the start of a cycle.
    void prepare(float sampleRate);
    /// @brief The panel as it stands; taken at the start of the next @ref process.
    void set(const Panel& panel) { p = panel; }
    Micro& micro() { return cpu; }   ///< its own 8021, to press keys on
    /// @brief @p frames of AUDIO OUT, 1.0 being the VCA flat out at VOLUME 10 (12 V on the board).
    ///        @p audioIn is the AUDIO IN jack, 1.0 being 1 V; null for nothing plugged in.
    ///        @p keys plays it instead of its own @ref micro, where there is one.
    void process(const float* audioIn, float* out, unsigned int frames, Keys* keys = nullptr);
    /// @brief The pitch after the glide, as a MIDI note.
    float noteNow() const { return glideV * 12.0f + static_cast<float>(Micro::midiOfCode0); }
    float lfoNow() const { return static_cast<float>(lfoPhase); }   ///< where the LFO is in its cycle, 0..1
    void hush() { ampEnv.v = filtEnv.v = ampWas = 0.0f, line.fill(0.0f); }   ///< @brief Quiet at once.
    /// @brief Nothing more comes out: the amplifier's envelope is under what opens the VCA.
    bool silent() const { return !gateNow && ampEnv.v < shut; }
    /// @name The knobs' laws, at @p k 0..1
    /// For settings made for other ones (ProOne::convert).
    /// @{
    static float loopGain(float k);   ///< RESONANCE: the loop gain, 4 sings
    static float cutoffAt(float k);   ///< CUTOFF: Hz, with nothing else moving the filter
    static float envOctavesPerVolt(float k);   ///< ENVELOPE AMOUNT: octaves of cutoff for a volt of envelope
    static float keyOctavesPerVolt(float k);   ///< KEYBOARD AMOUNT: for a volt (an octave) of keyboard; 1 tracks
    static float attackSeconds(float k);   ///< an attack's or a release's time constant
    static float decaySeconds(float k);   ///< a decay's
    static float lfoHz(float k);   ///< the LFO's rate
    static float glideVoltsPerSecond(float k);   ///< GLIDE: octaves a second
    static float aOctaves(float k);              ///< FREQUENCY, from its 0.
    static float bOctaves(float k, bool lo);     ///< ... from NORMAL's 0; @p lo: on LO FREQ.
    /// @}
    /// @brief The GATE LED.
    bool gate() const { return gateNow; }
    /// @brief Oscillator A's pitch as last set, in Hz: for tests, as the next two.
    float oscAHz() const { return lastAHz; }
    float cutoffHz() const { return lastCutoffHz; }   ///< the filter's cutoff as last set, Hz
    float envelope(int which) const { return which ? ampEnv.v : filtEnv.v; }   ///< 0 the filter's, else the amplifier's: volts, 0..5
    static constexpr int oversample = 4;   ///< steps of the circuit a sample

private:
    /// @brief A CEM 3340's core: the phase of its sawtooth (0..1 for 0..10 V).
    struct Vco {
        double phase = 0.0;
        bool high = false;      ///< The pulse comparator's output.
    };
    /// @brief A CEM 3310.
    struct Env {
        float v = 0.0f;
        bool attacking = false;
    };
    void stepEnv(Env& e, bool gate, bool trigger, float ka, float kd, float kr, float sustain);
    float stage(float in, float& s, float g, bool odd);

    Panel p;
    Micro cpu;
    Derived d;
    float fs = 48000.0f, fsOver = 192000.0f;
    Vco a, b;
    double lfoPhase = 0.0;
    Env filtEnv, ampEnv;
    static constexpr float shut = 0.06f;     ///< Volts of envelope: 0.2 V under Q104's turn-on at full VOLUME.
    void slew(float& volts, float to, float perSample) const;
    float glideV = 0.0f, glideB = 0.0f, autoPulse = 0.0f;
    float held = 0.0f;                       // the S&H mod's, volts
    std::uint32_t dice = 0x2545F491u;
    float pinks[3] = {0, 0, 0}, redLp = 0.0f;
    bool gateNow = false, gateWas = false;
    float ampWas = 0.0f;
    // the oscillators' summers a sample back: an edge's correction reaches the sample before it
    float aHold = 0.0f, bHold = 0.0f;
    float bOut = 0.0f;                       // OSC B's summer (U105-1), the modulation source
    float s1 = 0, s2 = 0, s3 = 0, s4 = 0;    // the 3320's pole capacitors
    float y4 = 0.0f, hp = 0.0f;              // its output, and C143
    float noiseLp = 0.0f, preHp1 = 0.0f, preHp2 = 0.0f, extWas = 0.0f;
    float driftA = 0.0f, driftB = 0.0f;      // octaves: the chips' slow wander
    std::uint32_t rng = 0x12345678u;
    std::array<float, 128> fir{};            // the way back down to the rate
    std::array<float, 256> line{};
    int lineAt = 0, taps = 96;
    int quiet = 0;                           // zeros gone into the filter since the amplifier shut (Panel::rest)
    float lastAHz = 0.0f, lastCutoffHz = 0.0f;
};

}  // namespace p1
