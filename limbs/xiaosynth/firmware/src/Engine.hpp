#pragma once
/// @file Engine.hpp
/// @brief The XIAO MIDI Synthesizer's firmware logic, free of Arduino: it runs on the ESP32-C3 and
///        in the host test (../test).
///
/// What comes from the core (USB serial) goes to the SAM2695 (UART, 31250 baud) through four steps:
/// - **Parser**: bytes into whole messages (running status in, SysEx up to Engine::maxSysex).
/// - **Shadow**: everything that sets the chip's state (CC, RPN, NRPN, programs, GS SysEx) is kept,
///   so it can be saved to flash, put back after a power cut, stored in slots and reported to the
///   core on request (the CTRLR panel reads it).
/// - **Layer**: a channel can drive a partner channel too (unison, layer, split), with detune,
///   transpose, level and stereo spread; and every channel has a velocity curve.
/// - **Queue**: messages wait for room in the UART. While they wait, a newer value of the same
///   controller, NRPN, pitch bend or pressure replaces the older one, and an NRPN or RPN whose
///   number the chip already has selected is sent as its data entry alone.
///
/// The firmware's own controls are NRPNs 70xxh on the channel they set (Engine::FwParam), and its
/// commands are SysEx F0 7D 58 cc ... F7 (Engine::Command). Neither reaches the chip.

#include <cstddef>
#include <cstdint>

namespace xiao {

/// @brief What the engine needs from the board.
class Io {
public:
    virtual ~Io() = default;
    /// @brief Bytes the chip's UART can take now without waiting.
    virtual std::size_t chipRoom() = 0;
    /// @brief Send @p n bytes to the SAM2695 (never more than chipRoom() said).
    virtual void toChip(const std::uint8_t* bytes, std::size_t n) = 0;
    /// @brief Bytes the USB link to the core can take now (0: nobody is listening).
    virtual std::size_t hostRoom() = 0;
    /// @brief Send @p n bytes to the core.
    virtual void toHost(const std::uint8_t* bytes, std::size_t n) = 0;
    /// @brief Keep @p n bytes under @p slot (-1: the running state, 0-7: the user's slots).
    /// @return whether it was written
    virtual bool save(int slot, const std::uint8_t* bytes, std::size_t n) = 0;
    /// @brief Read back what save() kept under @p slot, at most @p capacity bytes.
    /// @return how many bytes were read (0: nothing there)
    virtual std::size_t load(int slot, std::uint8_t* bytes, std::size_t capacity) = 0;
    /// @brief Milliseconds since start.
    virtual std::uint32_t now() = 0;
    /// @brief Restart into the chip's USB download mode, for esptool (a board whose USB is MIDI
    ///        has no other way there short of its BOOT button). The default: nothing to do.
    virtual void toLoader() {}
};

/// @brief The firmware's MIDI engine (see the file's description).
class Engine {
public:
    static constexpr std::uint8_t manufacturer = 0x7D;   ///< SysEx: non-commercial ID
    static constexpr std::uint8_t device = 0x58;         ///< SysEx: 'X', this firmware
    static constexpr std::uint8_t fwMsb = 0x70;          ///< NRPN MSB of the firmware's own controls
    static constexpr std::uint8_t version[4] = {2, 0, 0, 0};   ///< reported to an identity request
    static constexpr std::size_t maxSysex = 512;         ///< longer SysEx messages are dropped
    static constexpr int slots = 8;                      ///< user slots for STORE / RECALL
    static constexpr std::uint32_t saveDelayMs = 3000;   ///< quiet time before the state is saved
    static constexpr std::uint32_t resetHoldMs = 150;    ///< after a chip reset: its 50 ms and the UART's backlog

    /// @brief The firmware's controls: NRPN 70xxh, on the channel they set.
    enum FwParam : std::uint8_t {
        fwMode = 0,        ///< 0 off, 1 unison, 2 layer, 3 split
        fwPartner = 1,     ///< the partner channel, 0-15
        fwProgram = 2,     ///< the partner's program (layer, split)
        fwDetune = 3,      ///< 0-64: the two channels' fine tune apart, in RPN 0001h steps (~1.6 cents)
        fwTranspose = 4,   ///< the partner's transpose: 40-88 = -24..+24 semitones, 64 none
        fwLevel = 5,       ///< the partner's volume, as a share of the channel's (127: the same)
        fwSpread = 6,      ///< 0-64: the two channels' pan apart
        fwSplit = 7,       ///< split: notes below it play on the partner
        fwVelocity = 8,    ///< velocity curve: 0 linear, 1 soft, 2 hard, 3 fixed (100)
        fwCount = 9
    };
    /// @brief Layer modes (FwParam::fwMode).
    enum Mode : std::uint8_t { modeOff = 0, modeUnison = 1, modeLayer = 2, modeSplit = 3 };

    /// @brief The firmware's commands: SysEx F0 7D 58 cc [arg] F7.
    enum Command : std::uint8_t {
        cmdDump = 0x01,       ///< F0 7D 58 01 ch F7: report the whole state to the core, framed by
                              ///< dumpBegin / dumpEnd (the chip's global NRPNs on channel ch)
        cmdDumpBegin = 0x02,  ///< (to the core) a dump starts
        cmdDumpEnd = 0x03,    ///< (to the core) the dump is done
        cmdPart = 0x04,       ///< (to the core) F0 7D 58 04 ch bank mono portamento F7, in a dump
        cmdPlay = 0x05,       ///< F0 7D 58 05 ch note F7: play the note briefly (the panel's drum note, as chosen)
        cmdSlotInfo = 0x06,   ///< F0 7D 58 06 slot F7: answered with an ack whose ok says the slot holds a state
        cmdStore = 0x10,      ///< F0 7D 58 10 slot F7: keep the state in slot 0-7
        cmdRecall = 0x11,     ///< F0 7D 58 11 slot F7: reset the chip and put that slot's state on it
        cmdInit = 0x12,       ///< reset the chip and forget everything, the firmware's controls too
        cmdAck = 0x20,        ///< (to the core) F0 7D 58 20 command slot ok F7
        cmdLoader = 0x7E,     ///< F0 7D 58 7E F7: restart into the USB download mode (Io::toLoader)
    };

    explicit Engine(Io& io);

    /// @brief Silence whatever the boot ROM's log played (it prints on the pin that feeds the
    ///        chip), then bring the chip back to the saved state. Call once at start, after the
    ///        chip's 50 ms.
    void begin();
    /// @brief Bytes from the core.
    void fromHost(const std::uint8_t* bytes, std::size_t n);
    /// @brief Whether there is room for another 64 bytes from the core (else leave them waiting).
    bool wantsInput() const;
    /// @brief Move queued messages on to the chip and the core, and save when it is time.
    void poll();

    /// @brief Button A: sustain, sound and every note off on all channels (after what is queued).
    void panic();
    /// @brief Button B: a test note on the focus channel, on while held.
    void audition(bool down);
    /// @brief Buttons C and D: the focus channel's program down (-1) or up (+1), told to the core too.
    void stepProgram(int step);
    /// @brief The channel the buttons play and step: the last one the core played or set a program on.
    int focus() const { return focusChannel; }

    /// @brief Serialise the state into @p out (at most @p capacity bytes).
    /// @return its length, 0 if it did not fit
    std::size_t serialise(std::uint8_t* out, std::size_t capacity) const;
    /// @brief Replace the state with a serialised one.
    /// @return false if @p bytes is not a state (the state is left empty then)
    bool deserialise(const std::uint8_t* bytes, std::size_t n);

    // --- for the test ---
    /// @brief How many messages are waiting for the chip.
    std::size_t queued() const { return (qTail - qHead + queueSize) % queueSize; }
    /// @brief A stored controller, -1 if none was set.
    int storedCc(int channel, int cc) const;
    /// @brief A stored RPN (@p rpn) or NRPN value, -1 if none was set.
    int storedParam(int channel, bool rpn, int msb, int lsb) const;
    /// @brief A stored program, -1 if none was set.
    int storedProgram(int channel) const { return parts[channel & 15].program; }
    /// @brief Messages dropped because the queue was full.
    unsigned dropped() const { return lost; }

    static constexpr std::size_t stateCapacity = 12 * 1024;   ///< the largest serialised state

private:
    // ---- parser ----
    struct Parser {
        std::uint8_t status = 0, data[2] = {0, 0};
        int have = 0;
        bool inSysex = false, overflow = false;
        std::uint8_t sysex[maxSysex];
        std::size_t sysexLen = 0;
    };
    Parser parser;
    void feed(std::uint8_t b);
    void message(const std::uint8_t* m, std::size_t n);

    // ---- shadow ----
    struct Part {
        std::uint8_t cc[128];
        std::uint8_t ccSet[16];
        std::int16_t program = -1;
        std::uint8_t bank = 0, bankLsb = 0;
        bool bankSet = false, bankLsbSet = false, mono = false, monoSet = false;
        // the input's NRPN / RPN selection
        std::uint8_t selMsb = 127, selLsb = 127;
        bool selRpn = false, selValid = false;
    };
    struct ParamEntry {
        std::uint8_t ch, rpn, msb, lsb, val;
    };
    struct GsEntry {
        std::uint8_t dev, a1, a2, a3, n;
        std::uint8_t d[16];
    };
    static constexpr std::size_t maxParams = 768, maxGs = 96;
    Part parts[16];
    ParamEntry params[maxParams];
    std::size_t paramCount = 0;
    GsEntry gs[maxGs];
    std::size_t gsCount = 0;
    bool masterSet = false;
    std::uint8_t masterLsb = 0, masterMsb = 127;
    std::uint8_t fw[16][fwCount];   ///< the firmware controls' values, from the shadow

    void clearChipState(bool firmwareToo);
    void setCc(int ch, int cc, int v);
    void unsetCc(int ch, int cc);
    ParamEntry* findParam(int ch, bool rpn, int msb, int lsb);
    const ParamEntry* findParam(int ch, bool rpn, int msb, int lsb) const;
    void storeParam(int ch, bool rpn, int msb, int lsb, int v);
    void storeGs(const std::uint8_t* m, std::size_t n);
    int ccOr(int ch, int cc, int fallback) const;
    int paramOr(int ch, bool rpn, int msb, int lsb, int fallback) const;
    void changed();

    // ---- handling ----
    void channelMessage(const std::uint8_t* m, std::size_t n);
    void param(int ch, bool rpn, int msb, int lsb, int v, bool store);
    void sysex(const std::uint8_t* m, std::size_t n);
    void command(const std::uint8_t* m, std::size_t n);
    void chipReset(bool firmwareToo);
    void resetChip();
    void ack(int cmd, int slot, bool ok);
    bool parse(const std::uint8_t* bytes, std::size_t n, bool apply);

    // ---- layer ----
    std::int8_t partnerNote[16][128];   ///< what the partner plays for each held note, -1 none
    int partnerOf(int ch) const;
    int curve(int ch, int v) const;
    void route(const std::uint8_t* m, std::size_t n);
    void routeParam(int ch, bool rpn, int msb, int lsb, int v);
    void routeFw(int ch, int which, int v, bool replaying);
    void releasePartner(int ch);
    void syncPartner(int ch);
    void restoreMain(int ch);

    // ---- queue ----
    enum class Kind : std::uint8_t { raw, cc, param, bend, pressure, pause };
    struct Event {
        Kind kind;
        std::uint8_t ch, a, b, c, d;   ///< cc: a=number b=value; param: a=rpn b=msb c=lsb d=value; bend: a=lsb b=msb
        std::uint8_t len;               ///< raw: bytes (len <= 3), else from the pool
        std::uint8_t bytes[3];
        std::uint16_t poolAt, poolLen;
    };
    static constexpr std::size_t queueSize = 512, poolSize = 8192;
    Event queue[queueSize];
    std::size_t qHead = 0, qTail = 0;
    std::uint8_t pool[poolSize];
    std::size_t pHead = 0, pTail = 0, pUsed = 0;
    struct ChipSel {
        bool valid = false, rpn = false;
        std::uint8_t msb = 0, lsb = 0;
    } chipSel[16];
    std::uint32_t holdUntil = 0;
    bool holding = false;
    unsigned lost = 0;

    std::size_t sent = 0;   ///< bytes of the head SysEx already sent
    bool push(const Event& e);
    Event* waiting(const Event& e);
    void emit(const std::uint8_t* m, std::size_t n);   ///< a message to the chip, through the queue
    void emitCc(int ch, int cc, int v);
    void emitParam(int ch, bool rpn, int msb, int lsb, int v);
    void emitBend(int ch, int lsb, int msb);
    void emitPressure(int ch, int v);
    void emitPause();
    std::size_t queueFree() const { return queueSize - 1 - queued(); }
    bool drainOne();

    // ---- walking the state (replay to the chip, dump to the core) ----
    struct Item {
        bool isParam = false;
        std::uint8_t ch = 0, rpn = 0, msb = 0, lsb = 0, val = 0;
        std::uint8_t bytes[32];
        std::size_t len = 0;
    };
    struct Cursor {
        bool active = false;
        int stage = 0;
        std::size_t i = 0, j = 0;
    };
    bool next(Cursor& c, Item& it, bool forHost) const;
    static void fillParam(const ParamEntry& e, int ch, Item& it, bool forHost);
    Cursor replay, dump;
    int dumpChannel = 0;   ///< the chip's global NRPNs go to the core on this channel (the asking panel's)
    void pumpReplay();
    void pumpDump();

    // ---- the rest ----
    Io& io;
    int focusChannel = 0;
    int auditionNote = -1;
    int playChannel = -1, playNote = 0;   ///< cmdPlay's note, ended at playOff
    std::uint32_t playOff = 0;
    static constexpr std::uint32_t playMs = 300;
    bool dirty = false;
    std::uint32_t lastChange = 0;
    std::uint8_t scratch[stateCapacity];
};

}  // namespace xiao
