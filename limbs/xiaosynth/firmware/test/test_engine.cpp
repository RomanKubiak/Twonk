/// @file test_engine.cpp
/// @brief Host test of the XIAO firmware's engine (../src/Engine.cpp): what reaches the chip and the
///        core for what the core sends. Run: make (or ../../build.sh test).
#include "Engine.hpp"
#include "UsbMidi.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

using Bytes = std::vector<std::uint8_t>;

/// @brief A board: the chip's and the core's bytes, a settable UART room, files in memory.
struct FakeIo : xiao::Io {
    Bytes chip, host;
    std::size_t room = 100000;
    std::uint32_t ms = 1000;
    std::map<int, Bytes> files;
    std::size_t chipRoom() override { return room; }
    void toChip(const std::uint8_t* b, std::size_t n) override
    {
        if (n > room) std::printf("FAIL: %zu bytes to the chip with room for %zu\n", n, room), ++failures;
        chip.insert(chip.end(), b, b + n);
        if (room < 100000) room -= n;
    }
    std::size_t hostRoom() override { return 100000; }
    void toHost(const std::uint8_t* b, std::size_t n) override { host.insert(host.end(), b, b + n); }
    bool save(int slot, const std::uint8_t* b, std::size_t n) override
    {
        files[slot] = Bytes(b, b + n);
        return true;
    }
    std::size_t load(int slot, std::uint8_t* b, std::size_t cap) override
    {
        auto it = files.find(slot);
        if (it == files.end() || it->second.size() > cap) return 0;
        std::memcpy(b, it->second.data(), it->second.size());
        return it->second.size();
    }
    std::uint32_t now() override { return ms; }
    int loaders = 0;
    void toLoader() override { ++loaders; }
};

void send(xiao::Engine& e, const Bytes& b) { e.fromHost(b.data(), b.size()); }

/// @brief Whether @p hay holds @p needle as consecutive bytes.
bool has(const Bytes& hay, const Bytes& needle)
{
    if (needle.size() > hay.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i)
        if (std::equal(needle.begin(), needle.end(), hay.begin() + static_cast<long>(i))) return true;
    return false;
}

Bytes nrpn(int ch, int msb, int lsb, int v)
{
    const std::uint8_t st = static_cast<std::uint8_t>(0xB0 | ch);
    return {st, 99, static_cast<std::uint8_t>(msb), st, 98, static_cast<std::uint8_t>(lsb), st, 6, static_cast<std::uint8_t>(v)};
}

Bytes gsDt1(int a1, int a2, int a3, int v)
{
    const int sum = (a1 + a2 + a3 + v) % 128;
    return {0xF0, 0x41, 0x10, 0x42, 0x12, static_cast<std::uint8_t>(a1), static_cast<std::uint8_t>(a2), static_cast<std::uint8_t>(a3),
            static_cast<std::uint8_t>(v), static_cast<std::uint8_t>((128 - sum) % 128), 0xF7};
}

// one engine at a time: it is large (its queue, pool and scratch), so it lives here, not on the stack
FakeIo io;
xiao::Engine* engine = nullptr;
xiao::Engine& fresh()
{
    alignas(xiao::Engine) static unsigned char storage[sizeof(xiao::Engine)];
    if (engine) engine->~Engine();
    io = FakeIo{};
    engine = new (storage) xiao::Engine(io);
    return *engine;
}

void passThrough()
{
    auto& e = fresh();
    send(e, {0x90, 60, 100, 62, 90});   // running status
    e.poll();
    CHECK(io.chip == Bytes({0x90, 60, 100, 0x90, 62, 90}));
    io.chip.clear();
    send(e, {0xF8, 0xFA, 0x80, 60, 0});   // real time dropped
    e.poll();
    CHECK(io.chip == Bytes({0x80, 60, 0}));
}

void nrpnSelection()
{
    auto& e = fresh();
    send(e, nrpn(0, 0x01, 0x20, 80));
    e.poll();
    CHECK(io.chip == nrpn(0, 0x01, 0x20, 80));
    io.chip.clear();
    send(e, nrpn(0, 0x01, 0x20, 81));   // the same number: its data entry alone
    e.poll();
    CHECK(io.chip == Bytes({0xB0, 6, 81}));
    CHECK(e.storedParam(0, false, 0x01, 0x20) == 81);
    io.chip.clear();
    send(e, {0xB0, 121, 0});            // reset controllers: the chip's selection is unknown again
    send(e, nrpn(0, 0x01, 0x20, 82));
    e.poll();
    CHECK(has(io.chip, nrpn(0, 0x01, 0x20, 82)));
}

void coalescing()
{
    auto& e = fresh();
    io.room = 0;
    for (int v = 0; v < 20; ++v) send(e, {0xB0, 74, static_cast<std::uint8_t>(v)});
    send(e, {0xE0, 0, 0x40});
    send(e, {0xE0, 0, 0x50});
    send(e, nrpn(1, 0x37, 0x07, 10));
    send(e, nrpn(1, 0x37, 0x07, 90));
    e.poll();
    CHECK(io.chip.empty());
    CHECK(e.queued() == 3);
    io.room = 100000;
    e.poll();
    CHECK(io.chip == Bytes({0xB0, 74, 19, 0xE0, 0, 0x50, 0xB1, 99, 0x37, 0xB1, 98, 0x07, 0xB1, 6, 90}));
    // switches keep every step
    io.room = 0;
    io.chip.clear();
    send(e, {0xB0, 64, 127});
    send(e, {0xB0, 64, 0});
    io.room = 100000;
    e.poll();
    CHECK(io.chip == Bytes({0xB0, 64, 127, 0xB0, 64, 0}));
}

void longSysex()
{
    auto& e = fresh();
    Bytes s = {0xF0, 0x00, 0x20, 0x00};
    s.resize(300, 0x11);
    s.push_back(0xF7);
    send(e, s);
    io.room = 100;
    e.poll();
    CHECK(io.chip.size() == 100);
    io.room = 100000;
    e.poll();
    CHECK(io.chip == s);
}

void shadowAndReplay()
{
    auto& e = fresh();
    send(e, {0xB2, 0, 127, 0xC2, 5, 0xB2, 7, 90, 0xB2, 64, 127});
    send(e, nrpn(2, 0x01, 0x21, 100));
    send(e, nrpn(2, 0x37, 0x5F, 0x3B));
    send(e, gsDt1(0x40, 0x01, 0x30, 3));
    send(e, {0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x00, 0x50, 0xF7});
    e.poll();
    CHECK(e.storedProgram(2) == 5);
    CHECK(e.storedCc(2, 7) == 90);
    CHECK(e.storedCc(2, 64) == -1);   // a pedal is not kept
    // saved after a quiet while
    CHECK(io.files.count(-1) == 0);
    io.ms += xiao::Engine::saveDelayMs;
    e.poll();
    CHECK(io.files.count(-1) == 1);
    const Bytes saved = io.files[-1];
    // a new start: the same comes back to the chip
    auto& f = fresh();
    io.files[-1] = saved;
    f.begin();
    for (int i = 0; i < 4; ++i) f.poll();
    CHECK(has(io.chip, gsDt1(0x40, 0x01, 0x30, 3)));
    CHECK(has(io.chip, {0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x00, 0x50, 0xF7}));
    CHECK(has(io.chip, nrpn(0, 0x37, 0x5F, 0x3B)));
    CHECK(has(io.chip, {0xB2, 0, 127}));
    CHECK(has(io.chip, {0xC2, 5}));
    CHECK(has(io.chip, {0xB2, 7, 90}));
    CHECK(has(io.chip, nrpn(2, 0x01, 0x21, 100)));
    CHECK(!has(io.chip, {0xB2, 64, 127}));
    CHECK(f.storedProgram(2) == 5);
    // a broken file is refused, and changes nothing
    Bytes bad = saved;
    bad.pop_back();
    CHECK(!f.deserialise(bad.data(), bad.size()));
    CHECK(f.storedProgram(2) == 5);
}

void gsOverlap()
{
    auto& e = fresh();
    // a scale tuning block, then one note of it, then the block again: the last write wins
    Bytes block = {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x11, 0x40};
    for (int i = 0; i < 12; ++i) block.push_back(0x40);
    block.push_back(0x00), block.push_back(0xF7);
    send(e, block);
    send(e, gsDt1(0x40, 0x11, 0x43, 0x50));
    send(e, block);
    std::uint8_t buf[xiao::Engine::stateCapacity];
    const std::size_t n = e.serialise(buf, sizeof buf);
    auto& f = fresh();
    CHECK(f.deserialise(buf, n));
    io.files[-1] = Bytes(buf, buf + n);
    f.begin();
    for (int i = 0; i < 4; ++i) f.poll();
    CHECK(!has(io.chip, gsDt1(0x40, 0x11, 0x43, 0x50)));
}

void resets()
{
    auto& e = fresh();
    send(e, {0xB0, 7, 50});
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwVelocity, 3));
    send(e, {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7});   // GS reset
    CHECK(e.storedCc(0, 7) == -1);
    CHECK(e.storedParam(0, false, xiao::Engine::fwMsb, xiao::Engine::fwVelocity) == 3);   // ours stay
    send(e, {0x90, 60, 20});
    e.poll();
    CHECK(!has(io.chip, {0x90, 60, 100}));   // held back: the chip is starting again
    io.ms += xiao::Engine::resetHoldMs;
    e.poll();
    CHECK(has(io.chip, {0x90, 60, 100}));    // and the fixed velocity curve applies
    // 375Fh = 45h is a reset too
    send(e, {0xB0, 7, 50});
    send(e, nrpn(0, 0x37, 0x5F, 0x45));
    CHECK(e.storedCc(0, 7) == -1);
    send(e, {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7});   // GM on
    CHECK(e.storedParam(0, false, 0x37, 0x5F) == -1);
}

void identity()
{
    auto& e = fresh();
    send(e, {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7});
    e.poll();
    CHECK(io.chip.empty());
    CHECK(has(io.host, {0xF0, 0x7E, 0x7F, 0x06, 0x02, 0x7D, 0x58}));
}

void dump()
{
    auto& e = fresh();
    send(e, {0xB3, 0, 127, 0xC3, 9, 0xB3, 126, 0, 0xB3, 65, 127, 0xB3, 91, 33});
    send(e, nrpn(3, 0x37, 0x07, 100));
    send(e, nrpn(3, xiao::Engine::fwMsb, xiao::Engine::fwMode, 1));
    send(e, {0xF0, 0x7D, 0x58, 0x01, 0x03, 0xF7});
    e.poll();
    CHECK(io.chip.size() > 0 && !has(io.chip, {0xF0, 0x7D}));   // the command is not the chip's
    const Bytes begin = {0xF0, 0x7D, 0x58, 0x02, 0xF7}, end = {0xF0, 0x7D, 0x58, 0x03, 0xF7};
    CHECK(io.host.size() > 10 && std::equal(begin.begin(), begin.end(), io.host.begin()));
    CHECK(std::equal(end.begin(), end.end(), io.host.end() - 5));
    CHECK(has(io.host, {0xC3, 9}));
    CHECK(has(io.host, {0xB3, 91, 33}));
    CHECK(has(io.host, nrpn(3, 0x37, 0x07, 100)));   // the chip's own, on the asking channel
    CHECK(has(io.host, nrpn(3, xiao::Engine::fwMsb, xiao::Engine::fwMode, 1)));
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x04, 3, 127, 1, 1, 0xF7}));   // bank, mono, portamento
}

void unison()
{
    auto& e = fresh();
    send(e, {0xC0, 20, 0xB0, 7, 100, 0xB0, 10, 64});
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwPartner, 5));
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwDetune, 10));
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwSpread, 20));
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwTranspose, 76));   // +12
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwMode, xiao::Engine::modeUnison));
    e.poll();
    CHECK(has(io.chip, {0xC5, 20}));                   // the partner takes the program
    CHECK(has(io.chip, {0xB0, 10, 44}));               // pans apart
    CHECK(has(io.chip, {0xB5, 10, 84}));
    CHECK(has(io.chip, {0xB0, 101, 0, 0xB0, 100, 1, 0xB0, 6, 59}));   // fine tunes apart
    CHECK(has(io.chip, {0xB5, 101, 0, 0xB5, 100, 1, 0xB5, 6, 69}));
    io.chip.clear();
    send(e, {0x90, 60, 100});
    send(e, {0xE0, 0, 0x60});
    send(e, {0xC0, 21});
    send(e, {0x80, 60, 0});
    e.poll();
    CHECK(io.chip == Bytes({0x90, 60, 100, 0x95, 72, 100, 0xE0, 0, 0x60, 0xE5, 0, 0x60, 0xC0, 21, 0xC5, 21, 0x80, 60, 0, 0x85, 72, 64}));
    // a note held while the layer goes off still ends on the partner
    io.chip.clear();
    send(e, {0x90, 64, 100});
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwMode, xiao::Engine::modeOff));
    e.poll();
    CHECK(has(io.chip, {0x85, 76, 64}));
    CHECK(has(io.chip, {0xB0, 10, 64}));   // the channel's own pan back
    io.chip.clear();
    send(e, {0x80, 64, 0});
    e.poll();
    CHECK(io.chip == Bytes({0x80, 64, 0}));
}

void split()
{
    auto& e = fresh();
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwProgram, 33));
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwSplit, 60));
    send(e, nrpn(0, xiao::Engine::fwMsb, xiao::Engine::fwMode, xiao::Engine::modeSplit));
    e.poll();
    CHECK(has(io.chip, {0xCF, 33}));   // partner: channel 16 by default, its own program
    io.chip.clear();
    send(e, {0x90, 50, 90, 0x90, 70, 90});
    e.poll();
    CHECK(io.chip == Bytes({0x9F, 50, 90, 0x90, 70, 90}));
}

void slots()
{
    auto& e = fresh();
    send(e, {0xC1, 40, 0xB1, 7, 77});
    send(e, {0xF0, 0x7D, 0x58, 0x10, 2, 0xF7});   // store in slot 2
    e.poll();
    CHECK(io.files.count(2) == 1);
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x20, 0x10, 2, 1, 0xF7}));
    send(e, {0xC1, 41, 0xB1, 7, 10});
    io.chip.clear();
    io.host.clear();
    send(e, {0xF0, 0x7D, 0x58, 0x11, 2, 0xF7});   // recall it
    CHECK(e.storedProgram(1) == 40);
    CHECK(e.storedCc(1, 7) == 77);
    e.poll();
    CHECK(has(io.chip, {0xB0, 6, 0x45}));        // the chip is reset first ...
    CHECK(!has(io.chip, {0xC1, 40}));            // ... and given its 50 ms
    io.ms += xiao::Engine::resetHoldMs;
    for (int i = 0; i < 4; ++i) e.poll();
    CHECK(has(io.chip, {0xC1, 40}));
    CHECK(has(io.chip, {0xB1, 7, 77}));
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x20, 0x11, 2, 1, 0xF7}));
    CHECK(has(io.host, {0xC1, 40}));             // and the panel is told
    io.host.clear();
    send(e, {0xF0, 0x7D, 0x58, 0x11, 5, 0xF7});  // an empty slot
    e.poll();
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x20, 0x11, 5, 0, 0xF7}));
    CHECK(e.storedProgram(1) == 40);
    send(e, {0xF0, 0x7D, 0x58, 0x06, 2, 0xF7});   // slot 2 holds a state, slot 3 not
    send(e, {0xF0, 0x7D, 0x58, 0x06, 3, 0xF7});
    e.poll();
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x20, 0x06, 2, 1, 0xF7}));
    CHECK(has(io.host, {0xF0, 0x7D, 0x58, 0x20, 0x06, 3, 0, 0xF7}));
    send(e, {0xF0, 0x7D, 0x58, 0x12, 0xF7});      // init
    CHECK(e.storedProgram(1) == -1);
}

void play()
{
    auto& e = fresh();
    send(e, {0xF0, 0x7D, 0x58, 0x05, 9, 38, 0xF7});   // the panel's drum note, heard
    e.poll();
    CHECK(io.chip == Bytes({0x99, 38, 100}));
    io.ms += 299;
    e.poll();
    CHECK(io.chip.size() == 3);
    io.ms += 1;
    e.poll();
    CHECK(io.chip == Bytes({0x99, 38, 100, 0x89, 38, 64}));
}

void buttons()
{
    auto& e = fresh();
    send(e, {0xC4, 10, 0x94, 60, 1, 0x84, 60, 0});
    e.poll();
    CHECK(e.focus() == 4);
    io.host.clear();
    e.stepProgram(+1);
    e.poll();
    CHECK(has(io.chip, {0xC4, 11}));
    CHECK(io.host == Bytes({0xC4, 11}));
    e.stepProgram(-1);
    e.stepProgram(-1);
    CHECK(e.storedProgram(4) == 9);
    e.poll();
    io.chip.clear();
    e.audition(true);
    e.audition(false);
    e.poll();
    CHECK(io.chip == Bytes({0x94, 60, 100, 0x84, 60, 64}));
}

}  // namespace

/// @brief A byte stream through PacketWriter, the packets back through packetLength.
std::vector<Bytes> packets(const Bytes& in)
{
    xiao::PacketWriter w;
    std::vector<Bytes> out;
    for (auto b : in) w.feed(b, [&](const std::uint8_t* p) { out.push_back(Bytes(p, p + 4)); });
    return out;
}

void usbMidi()
{
    auto p = packets({0x90, 60, 100, 62, 0, 0xC3, 5, 0xD1, 40, 0xE0, 0, 0x40, 0xF8});
    CHECK(p.size() == 6);
    CHECK(p[0] == Bytes({0x09, 0x90, 60, 100}));
    CHECK(p[1] == Bytes({0x09, 0x90, 62, 0}));   // running status: the status put back
    CHECK(p[2] == Bytes({0x0C, 0xC3, 5, 0}));
    CHECK(p[3] == Bytes({0x0D, 0xD1, 40, 0}));
    CHECK(p[4] == Bytes({0x0E, 0xE0, 0, 0x40}));
    CHECK(p[5] == Bytes({0x0F, 0xF8, 0, 0}));
    // SysEx ending with 1, 2 and 3 bytes in the last packet
    CHECK(packets({0xF0, 1, 2, 0xF7}) == std::vector<Bytes>({{0x04, 0xF0, 1, 2}, {0x05, 0xF7, 0, 0}}));
    CHECK(packets({0xF0, 1, 2, 3, 0xF7}) == std::vector<Bytes>({{0x04, 0xF0, 1, 2}, {0x06, 3, 0xF7, 0}}));
    CHECK(packets({0xF0, 1, 0xF7}) == std::vector<Bytes>({{0x07, 0xF0, 1, 0xF7}}));
    CHECK(packets({0xF2, 1, 2, 0xF3, 4, 0xF6}) == std::vector<Bytes>({{0x03, 0xF2, 1, 2}, {0x02, 0xF3, 4, 0}, {0x05, 0xF6, 0, 0}}));
    // and back: each packet's length
    Bytes back;
    for (auto& q : packets({0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7, 0xB0, 7, 90, 0xC0, 3}))
        back.insert(back.end(), q.begin() + 1, q.begin() + 1 + xiao::packetLength(q[0]));
    CHECK(back == Bytes({0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7, 0xB0, 7, 90, 0xC0, 3}));
    CHECK(xiao::packetLength(0x00) == 0 && xiao::packetLength(0x01) == 0);
}

void loader()
{
    xiao::Engine& e = fresh();
    send(e, {0xF0, 0x7D, 0x58, 0x7E, 0xF7});
    e.poll();
    CHECK(io.loaders == 1);
}

void beginSilences()
{
    xiao::Engine& e = fresh();
    e.begin();
    for (int i = 0; i < 50; ++i) e.poll();
    CHECK(has(io.chip, {0xB0, 123, 0}) || has(io.chip, {0xB0, 120, 0}));
}

int main()
{
    usbMidi();
    loader();
    beginSilences();
    passThrough();
    nrpnSelection();
    coalescing();
    longSysex();
    shadowAndReplay();
    gsOverlap();
    resets();
    identity();
    dump();
    unison();
    split();
    slots();
    play();
    buttons();
    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("test_engine: all passed\n");
    return 0;
}
