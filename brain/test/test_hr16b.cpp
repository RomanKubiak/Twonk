// The HR-16:B's sound board as a cell (built only when its ROMs are there: src/DRUMS/HR16B/rom/README.md): what it
// tells its voices against what the unit's own firmware sent the chip, and the voices against lemus's chip, to
// the bit; every pad through the cell; its values; then the built cell through the host.
#define main hr16bMain
#include "DRUMS/HR16B/main.cpp"
#undef main

#include "hr16/core/dm3ag.h"

#include "BoardRig.hpp"

namespace {

/// @brief The commands the firmware (v2.0, run on lemus's HR-16:B) sends for its first kit at velocity 127.
struct Sent {
    int note;
    std::uint8_t cmd[5];
};
constexpr Sent sent[] = {{35, {0x00, 0x00, 0x10, 0x0f, 0x70}}, {38, {0x27, 0xe0, 0x10, 0x0d, 0x71}}, {39, {0xd1, 0xa8, 0x10, 0x0f, 0x73}}, {41, {0x91, 0xc6, 0x0a, 0x08, 0x18}},
                         {42, {0x65, 0xf0, 0x10, 0x0b, 0x32}}, {44, {0x67, 0x07, 0x10, 0x0b, 0x32}}, {45, {0x91, 0xc6, 0x10, 0x08, 0x77}}, {46, {0x6a, 0xb2, 0x10, 0x0b, 0x32}},
                         {48, {0x86, 0x0d, 0x10, 0x08, 0xd6}}, {49, {0xa3, 0xd9, 0x10, 0x08, 0x3b}}, {51, {0xb4, 0xf1, 0x10, 0x0b, 0xba}}, {62, {0xe8, 0xe9, 0x10, 0x1f, 0x3e}},
                         {63, {0x9e, 0xf6, 0x0d, 0x0b, 0x59}}, {65, {0xe5, 0xd0, 0x10, 0x1c, 0xbd}}, {67, {0xdf, 0x94, 0x10, 0x0f, 0x94}}, {68, {0xfa, 0x67, 0x10, 0x0f, 0x55}}};

struct Chip {
    hr16::Dm3ag chip;
    hr16::Analog analog;
    Chip()
    {
        analog.setParams(hr16::Analog::hr16b());
        analog.reset();
        chip.setRom(hr16b_sound, 1 << 20);
        chip.reset();
    }
    void frame(float to[hr16::kAnalogOversample][channels])
    {
        std::int32_t codes[4];
        chip.tick(codes);
        analog.frame(codes, to);
    }
};

/// @brief The unit against the chip given @p cmd: how far apart at most, in volts.
double apart(Hr16b& unit, const std::uint8_t (&cmd)[5], int frames)
{
    Chip chip;
    chip.chip.command(cmd);
    double most = 0.0;
    float a[hr16::kAnalogOversample][channels], b[hr16::kAnalogOversample][channels];
    for (int f = 0; f < frames; ++f) {
        unit.frame(a);
        chip.frame(b);
        for (int s = 0; s < hr16::kAnalogOversample; ++s)
            for (int c = 0; c < channels; ++c) most = std::max(most, std::fabs(static_cast<double>(a[s][c]) * 10.0 - static_cast<double>(b[s][c])));
        if (f > 20 && !unit.busy() && !chip.chip.busy()) break;
    }
    CHECK(unit.busy() == chip.chip.busy());
    return most;
}

void againstTheUnit()
{
    double most = 0.0;
    std::array<Hr16b::Set, pads> kit;
    for (int p = 0; p < pads; ++p) kit[static_cast<std::size_t>(p)] = {soundList[padList[p].sound].start, padList[p].tune, padList[p].under, padList[p].pan, padList[p].out};
    for (const Sent& s : sent) {
        Hr16b unit;
        unit.set = kit;
        unit.rest();
        CHECK(unit.hit(s.note, 127, {}));
        const double d = apart(unit, s.cmd, 200000);
        if (d > 1e-6) std::printf("hr16b: note %d is %.4f V off\n", s.note, d);
        most = std::max(most, d);
    }
    // every sound of the ROM, tuned, panned and out of OUT 2
    for (int k = 0; k < sounds; ++k) {
        Hr16b unit;
        const int start = soundList[k].start, tune = k * 7 % 32, pan = k % 7;
        unit.set[0] = {start, tune, 0, pan, k & 1};
        unit.rest();
        CHECK(unit.hit(35, 90, {}));   // 90: six eighths under
        const std::uint8_t cmd[5] = {static_cast<std::uint8_t>(start >> 8), static_cast<std::uint8_t>(start), static_cast<std::uint8_t>(tune), 0x09,
                                     static_cast<std::uint8_t>(pan << 5 | (k & 1 ? 0 : 0x10))};
        const double d = apart(unit, cmd, 60000);
        if (d > 1e-6) std::printf("hr16b: %s is %.4f V off\n", soundList[k].name, d);
        most = std::max(most, d);
    }
    std::printf("hr16b: at most %.2g V from the chip\n", most);
    CHECK(most < 1e-6);
}

void values()
{
    Rig<Cell> rig(describe);
    const auto kick = [&] { rig.play({{0, 35, 100}}, 24000); };
    kick();
    const float loud = rig.peak(0);
    CHECK(rig.peak(1) > loud * 0.9f && rig.peak(2) < 1e-4f && rig.peak(3) < 1e-4f);
    rig.set(pOut, 2.0f);
    kick();
    CHECK(rig.peak(2) > loud * 0.9f && rig.peak(3) > loud * 0.9f && rig.peak(0) < 1e-4f);
    rig.set(pPan, 3.0f);   // right
    kick();
    CHECK(rig.peak(3) > loud * 0.9f && rig.peak(2) < loud * 0.01f);
    rig.set(pPan, -3.0f);
    kick();
    CHECK(rig.peak(2) > loud * 0.9f && rig.peak(3) < loud * 0.01f);
    rig.set(pLevel, -12.0f);
    kick();
    CHECK(std::fabs(rig.peak(2) / loud - 0.25f) < 0.04f);
    rig.set(pLevel, 0.0f);
    rig.set(pTrim, -6.0f);
    rig.play({}, 256);   // the trim is gone to over a block
    kick();
    CHECK(std::fabs(rig.peak(2) / loud - 0.5f) < 0.03f);
    rig.set(pSound, 27.0f);   // a crash on the kick's pad
    kick();
    CHECK(rig.peak(2, 20000) > 0.003f);
    // the hats cut each other: one voice
    Rig<Cell> hats(describe);
    hats.play({{0, 46, 100}}, 24000);
    const float open = hats.peak(1, 14000);
    hats.play({}, 5 * 48000);
    hats.play({{0, 46, 100}, {6000, 42, 1}}, 24000);
    CHECK(open > 0.005f && hats.peak(1, 14000) < open * 0.2f);
    char text[32];
    hats.cell.paramText(pSound + 1, 8.0f, text, sizeof text);
    CHECK(std::string(text) == "TECHNO SNARE");
    float m[pads];
    hats.cell.readMeters(m, pads);
    CHECK(m[4] > 0.7f && m[2] > 0.0f && m[0] == 0.0f);
}

}  // namespace

int main()
{
    CHECK(drm::list[drm::hr16b].soundCount == pads);
    for (int p = 0; p < pads; ++p) CHECK(drm::list[drm::hr16b].sounds[p].note == padList[p].note);
    againstTheUnit();
    values();
    everySound<Cell>(drm::hr16b, describe);
    hosted("hr16b", "./hr16b_test", 35, 3);
    std::printf(failures ? "hr16b: %d FAILED\n" : "hr16b: ok\n", failures);
    return failures ? 1 : 0;
}
