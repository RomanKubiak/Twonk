// The R-100's sound board as a cell (built only when its ROM is there: src/DRUMS/R100/rom/README.md): its voices
// against lemus's chip, to the bit; every sound through the cell; its values; then the built cell through the host.
#define main r100Main
#include "DRUMS/R100/main.cpp"
#undef main

#include "BoardRig.hpp"

namespace {

void againstTheUnit()
{
    double most = 0.0;
    for (int k = 0; k < 3 * sounds; ++k) {
        const Sound& s = soundList[k % sounds];
        const int v = k % sounds % pads, velocity = k < sounds ? 127 : 70, tune = k < 2 * sounds ? 0 : k % 16 - 8, route = k % 3;
        R100 unit;
        unit.set[static_cast<std::size_t>(k % sounds)] = {s.level, tune, s.pan + 8, route};
        unit.rest();
        CHECK(unit.hit(s.note, velocity, {}));
        r100::Pcm chip;
        r100::Analog analog;
        analog.setRightPlugged(true);
        analog.reset();
        chip.setRom(r100_sound, 1 << 19);
        const int step = static_cast<int>(std::lround(4096.0 * std::exp2(tune / 12.0))), level = levelOf(s.level, 12, velocity);
        const std::uint8_t on = static_cast<std::uint8_t>((s.pan + 8) << 4 | (route == R100::individual ? 4 : route == R100::stereo ? 8 : 12) | 1);
        const std::uint8_t regs[6] = {on, static_cast<std::uint8_t>(s.first), static_cast<std::uint8_t>(s.end), static_cast<std::uint8_t>(level), static_cast<std::uint8_t>(step),
                                      static_cast<std::uint8_t>(step >> 8)};
        for (int r = 5; r >= 0; --r) chip.write(static_cast<std::uint8_t>(8 * v + r), regs[r]);
        float a[r100::kAnalogOversample][channels], b[r100::kAnalogOversample][r100::Analog::kMix + r100::Analog::kIndividual];
        double off = 0.0;
        for (int f = 0; f < 60000; ++f) {
            unit.frame(a);
            std::int32_t codes[r100::Pcm::kOutputs];
            chip.tick(codes);
            analog.frame(codes, b, true);
            for (int i = 0; i < r100::kAnalogOversample; ++i)
                for (int c = 0; c < channels; ++c)
                    off = std::max(off, std::fabs(static_cast<double>(a[i][c]) * (c < pads ? 10.0 : 10.0 / static_cast<double>(pairGain)) - static_cast<double>(b[i][c < pads ? r100::Analog::kMix + c : c - pads])));
        }
        CHECK(!unit.busy() && !chip.busy());
        if (off > 1e-6) std::printf("r100: %s is %.4f V off\n", s.label, off);
        most = std::max(most, off);
    }
    std::printf("r100: at most %.2g V from the chip\n", most);
    CHECK(most < 1e-6);
    // the level register as the firmware writes it, SENS 8
    CHECK(levelOf(15, 8, 127) == 0x7f && levelOf(12, 8, 127) == 0x7f && levelOf(12, 8, 101) == 127 - 6 - 13 && levelOf(15, 0, 1) == 0x7f && levelOf(0, 8, 127) == 0);
}

void values()
{
    Rig<Cell> rig(describe);
    const auto bass = [&] { rig.play({{0, 38, 100}}, 24000); };
    bass();
    const float loud = rig.peak(0);
    CHECK(rig.peak(8) < 1e-4f && rig.peak(9) < 1e-4f);
    rig.set(pOut, 2.0f);   // both
    bass();
    CHECK(std::fabs(rig.peak(0) / loud - 1.0f) < 0.01f && rig.peak(8) > loud * 0.7f && rig.peak(8) < loud * 1.4f && std::fabs(rig.peak(8) / rig.peak(9) - 1.0f) < 0.02f);
    rig.set(pOut, 1.0f);   // the pair alone
    rig.set(pPan, -7.0f);
    bass();
    std::printf("r100: hard left, the pair %.4f %.4f, INDIVIDUAL 1 %.5f\n", rig.peak(8), rig.peak(9), rig.peak(0));
    CHECK(rig.peak(0) < 1e-3f && rig.peak(8) > loud * 0.8f && rig.peak(9) < rig.peak(8) * 0.08f);   // (the unit's own sides leak 24 dB down)
    rig.set(pOut, 0.0f);
    rig.set(pLevel, 0.0f);
    bass();
    CHECK(rig.peak(0) < 1e-4f);
    rig.set(pLevel, 12.0f);
    rig.set(pSens, 0.0f);   // every velocity as loud
    rig.play({{0, 38, 10}}, 24000);
    const float soft = rig.peak(0);
    rig.play({}, 48000);
    rig.play({{0, 38, 127}}, 24000);
    CHECK(std::fabs(soft / rig.peak(0) - 1.0f) < 0.02f);
    // a pad's sounds are one voice: the closed hat (6) and the shaker (5) do not cut each other, the open and RIDE 1's pad neither
    Rig<Cell> one(describe);
    one.play({{0, 49, 100}}, 24000);   // CRASH 1
    const float ringing = one.peak(7, 14000);
    one.play({}, 5 * 48000);
    one.play({{0, 49, 100}, {6000, 51, 1}}, 24000);   // cut by CRASH 2, softly
    CHECK(ringing > 0.01f && one.peak(7, 14000) < ringing * 0.7f);
    float m[2 * pads];
    one.cell.readMeters(m, 2 * pads);
    CHECK(m[7] > 0.7f && std::lround(m[15] * 3.0f) == 2 && m[0] == 0.0f);
}

}  // namespace

int main()
{
    CHECK(drm::list[drm::r100].soundCount == sounds);
    for (int k = 0; k < sounds; ++k) CHECK(drm::list[drm::r100].sounds[k].note == soundList[k].note && drm::list[drm::r100].sounds[k].out == k % pads);
    againstTheUnit();
    values();
    everySound<Cell>(drm::r100, describe);
    hosted("r100", "./r100_test", 38, 1);
    std::printf(failures ? "r100: %d FAILED\n" : "r100: ok\n", failures);
    return failures ? 1 : 0;
}
