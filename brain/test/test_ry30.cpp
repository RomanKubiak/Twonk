// The RY30's tone generator as a cell (built only when its ROMs are there: src/DRUMS/RY30/rom/README.md): every preset
// voice against the unit itself, its own firmware running on lemus's board; what cuts what; every pad through the
// cell; its values; then the built cell through the host.
#define main ry30Main
#include "DRUMS/RY30/main.cpp"
#undef main

#include "ry30/core/machine.h"

#include "BoardRig.hpp"

#include <fstream>
#include <iterator>

namespace {

std::vector<std::uint8_t> load(const std::string& name)
{
    std::ifstream f("../src/DRUMS/RY30/rom/ry30_" + name + ".bin", std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

struct Unit {
    std::vector<std::uint8_t> program = load("prog"), wave = load("xj293a0"), state;
    std::unique_ptr<ry30::Machine> machine;
    ry30::Analog analog;
    Unit()
    {
        const auto second = load("xj294b0");
        wave.insert(wave.end(), second.begin(), second.end());
        state = ry30::Machine::factoryState(program, wave);
        machine = std::make_unique<ry30::Machine>(program, wave);
    }
    /// @brief As it leaves the factory, with voice @p v where MIDI note 60 plays it.
    void start(int v)
    {
        machine->loadState(state);
        auto& ram = machine->board().ram();
        std::copy_n(&ram[static_cast<std::size_t>(0x1bfa + 46 * v)], 46, &ram[0x1bfa + 46 * 60]);
        analog.reset();
    }
    void note(int n, int velocity)
    {
        for (const int b : {0x90, n, velocity}) machine->board().midiIn(static_cast<std::uint8_t>(b));
    }
    void frame(float to[4][4])
    {
        float out[4];
        machine->board().runFrame(out);
        analog.frame(out, to, 4);
    }
};

void againstTheUnit()
{
    Unit unit;
    double worst = -200.0;
    for (int v = 0; v < 2 * voices; ++v) {
        const int voice = v % voices, velocity = v < voices ? 100 : 20 + v * 37 % 107;
        unit.start(voice);
        Ry30 cell;
        cell.rest();
        cell.set[6] = {voice};
        unit.note(60, velocity);
        float a[4][4], b[4][4];
        int waited = 0;
        const std::uint32_t before = unit.machine->board().tg().keyOns();
        float raw[4];
        while (unit.machine->board().tg().keyOns() == before && waited++ < 1000) unit.machine->board().runFrame(raw);
        CHECK(waited < 1000);
        // the key-on's own frame is out already: the cell's likewise
        cell.hit(padList[6].note, velocity, {});
        cell.frame(b);
        double error = 0.0, power = 0.0, mine = 0.0;
        for (int f = 0; f < 36000; ++f) {
            unit.frame(a);
            cell.frame(b);
            for (int s = 0; s < 4; ++s)
                for (int c = 0; c < 2; ++c) {
                    const double x = static_cast<double>(a[s][c]), d = x - static_cast<double>(b[s][c]);
                    error += d * d;
                    power += x * x;
                    mine += static_cast<double>(b[s][c]) * b[s][c];
                }
        }
        const double off = 10.0 * std::log10((error + 1e-12) / (power + 1e-9));
        if (off > -35.0) std::printf("ry30: %.8s at velocity %d is %.1f dB off, %+.2f dB in all\n", table().voice[voice].name, velocity, off, 10.0 * std::log10(mine / power));
        CHECK(std::fabs(10.0 * std::log10(mine / power)) < 0.2);
        // at other velocities the firmware is some cycles sooner or later with a bend, and a noise's phase is another
        if (velocity == 100) worst = std::max(worst, off);
    }
    std::printf("ry30: the worst voice differs by %.1f dB from the unit's at velocity 100\n", worst);
    CHECK(worst < -45.0);
}

/// @brief One voice over another: as loud after it as on the unit.
void cutting()
{
    struct Pair {
        int first, second;
        const char* what;
    };
    Unit unit;
    // the unit's own notes for two voices: the one at 60, and one whose note is looked for
    for (const Pair& p : {Pair{53, 50, "open, closed"}, Pair{56, 55, "open 2, closed 2"}, Pair{53, 53, "open twice"}, Pair{58, 58, "POLY off twice"}, Pair{60, 60, "crash twice"}}) {
        double after[2] = {};
        unit.start(p.first);
        unit.note(60, 100);
        float a[4][4];
        for (int f = 0; f < 9600; ++f) unit.frame(a);
        auto& ram = unit.machine->board().ram();
        std::copy_n(&ram[static_cast<std::size_t>(0x1bfa + 46 * p.second)], 46, &ram[0x1bfa + 46 * 60]);
        // (its voice's number stays 60 there: the unit sees the same voice, so only the groups' and POLY's flags differ)
        unit.note(60, 1);
        for (int f = 0; f < 600; ++f) unit.frame(a);
        for (int f = 0; f < 9600; ++f) {
            unit.frame(a);
            after[0] += static_cast<double>(a[0][0]) * a[0][0];
        }
        Ry30 cell;
        cell.rest();
        cell.set[6] = {p.first};
        cell.set[7] = {p.second};
        cell.hit(padList[6].note, 100, {});
        for (int f = 0; f < 9600; ++f) cell.frame(a);
        cell.hit(padList[7].note, 1, {});
        for (int f = 0; f < 450; ++f) cell.frame(a);
        for (int f = 0; f < 9600; ++f) {
            cell.frame(a);
            after[1] += static_cast<double>(a[0][0]) * a[0][0];
        }
        std::printf("ry30: %-16s the unit %.6f, the cell %.6f\n", p.what, after[0], after[1]);
        CHECK(std::fabs(after[1] / after[0] - 1.0) < 0.05);
    }
}

void values()
{
    const auto play = [](const std::vector<std::pair<int, float>>& set, int note = 36) {
        auto rig = std::make_unique<Rig<Cell>>(describe);
        for (const auto& [i, x] : set) rig->set(i, x);
        rig->play({{0, note, 100}}, 48000);
        CHECK(rig->finite());
        return rig;
    };
    constexpr int kick = 6, snare = 7, open = 3;
    const auto plain = play({});
    const float loud = plain->peak(0);
    CHECK(plain->peak(2) < 1e-6f && plain->peak(3) < 1e-6f);
    const auto first = play({{pOut + kick, 1.0f}}), second = play({{pOut + kick, 2.0f}});
    CHECK(first->peak(0) < 1e-6f && first->peak(3) < 1e-6f && std::fabs(first->peak(2) / loud - 1.0f) < 0.2f);
    CHECK(second->peak(1) < 1e-6f && second->peak(2) < 1e-6f && second->peak(3) == first->peak(2));
    const auto left = play({{pPan + kick, -15.0f}}), right = play({{pPan + kick, 15.0f}});
    CHECK(left->peak(0) > loud * 1.2f && left->peak(1) < loud * 0.05f && right->peak(1) > loud * 1.2f && right->peak(0) < loud * 0.05f);
    CHECK(std::fabs(play({{pLevel + kick, -12.0f}})->peak(0) / loud - 0.25f) < 0.02f);
    CHECK(length95(play({{pTune + kick, 12.0f}})->channel(0)) < length95(plain->channel(0)) * 0.8);
    const auto hat = play({}, 46);
    CHECK(length95(play({{pDecay + open, -20.0f}}, 46)->channel(0)) < length95(hat->channel(0)) * 0.7);
    const auto drum = play({}, 38);
    CHECK(bright(play({{pFilter + snare, -48.0f}}, 38)->channel(0)) < bright(drum->channel(0)) * 0.8);
    const auto one = play({{pBalance + snare, 24.0f}}, 38), two = play({{pBalance + snare, -24.0f}}, 38);
    CHECK(one->channel(0) != two->channel(0) && power(one->channel(0)) < power(drum->channel(0)) * 1.5);
    const auto other = play({{pVoice + kick, 95.0f}});
    CHECK(other->channel(0) != plain->channel(0) && other->peak(0) > 0.01f);
    char text[32];
    plain->cell.paramText(pVoice, 1.0f, text, sizeof text);
    CHECK(std::string(text) == "Kik Dry2");
    float m[bankPads];
    plain->cell.readMeters(m, bankPads);
    CHECK(m[6] > 0.3f && m[6] < 0.5f && m[0] == 0.0f);
    const auto conga = play({}, 63);
    conga->cell.readMeters(m, bankPads);
    CHECK(m[7] > 0.8f);
}

}  // namespace

int main()
{
    CHECK(drm::list[drm::ry30].soundCount == pads);
    for (int p = 0; p < pads; ++p) CHECK(drm::list[drm::ry30].sounds[p].note == padList[p].note);
    std::thread a(againstTheUnit), b(cutting), c(values);
    everySound<Cell>(drm::ry30, describe);
    a.join();
    b.join();
    c.join();
    hosted("ry30", "./ry30_test", 36, 3);
    std::printf(failures ? "ry30: %d FAILED\n" : "ry30: ok\n", failures);
    return failures ? 1 : 0;
}
