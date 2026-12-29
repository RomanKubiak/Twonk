/// @file capture.cpp
/// @brief Runs at build time, on the machine that builds: boots the RY30's own firmware on lemus's model of its
///        board, has it play each preset voice at each velocity, and writes down what it tells the tone generator
///        (Voices.hpp). So the cell needs no firmware on the brain, and a hit is on its sample.
///
///     capture ry30_prog.bin ry30_xj293a0.bin ry30_xj294b0.bin voices.bin
#include "../Voices.hpp"
#include "ry30/core/machine.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <vector>

namespace {

// where the unit's memory has them after ALL CLEAR (program v1.10)
constexpr int record = 46, firstRecord = 0x1bfa, name = 5, flags = 3;
constexpr int firstBank = 0x16e8, bankNames = 0x17a8;
constexpr int slot = 60, note = 60;   // the voice MIDI note 60 plays: every voice in turn is put there

std::vector<std::uint8_t> load(const char* path)
{
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
int fail(const char* what)
{
    std::fprintf(stderr, "capture: %s\n", what);
    return 1;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 5) return fail("three ROMs and the file to write");
    const std::vector<std::uint8_t> program = load(argv[1]), second = load(argv[3]);
    std::vector<std::uint8_t> wave = load(argv[2]);
    wave.insert(wave.end(), second.begin(), second.end());
    if (program.size() != ry30::kProgramSize || wave.size() != ry30::kWaveSize) return fail("a ROM of another size");
    const std::vector<std::uint8_t> state = ry30::Machine::factoryState(program, wave);
    ry30::Machine unit(program, wave);
    if (!unit.loadState(state)) return fail("the unit does not start");
    ry30::Board& board = unit.board();
    auto& ram = board.ram();

    auto table = std::make_unique<ry::Table>();
    std::memcpy(table->magic, "RY30 1\0", 8);
    for (int b = 0; b < ry::banks; ++b) {
        std::copy_n(&ram[static_cast<std::size_t>(firstBank + b * ry::bankPads)], ry::bankPads, table->bank[b]);
        std::copy_n(&ram[static_cast<std::size_t>(bankNames + b * 10)], 10, table->bankName[b]);
        for (const std::uint8_t v : table->bank[b])
            if (v >= ry::voices) return fail("the pad banks are not where they should be");
    }
    std::vector<ry::Bend> bends;
    float out[ry30::Tg::kOutputs];
    for (int v = 0; v < ry::voices; ++v) {
        ry::Voice& voice = table->voice[v];
        for (int velocity = 1; velocity <= ry::velocities; ++velocity) {
            unit.loadState(state);
            std::copy_n(&ram[static_cast<std::size_t>(firstRecord + v * record)], record, &ram[static_cast<std::size_t>(firstRecord + slot * record)]);
            const std::uint8_t* own = &ram[static_cast<std::size_t>(firstRecord + slot * record)];
            std::copy_n(own + name, 8, voice.name);
            voice.poly = own[flags] >> 7;
            voice.group = own[flags] >> 4 & 7;
            board.takeIoLog();
            board.logIo = true;
            for (const int b : {0x90, note, velocity}) board.midiIn(static_cast<std::uint8_t>(b));
            // its two channels, by the select mask they are written with, and the first is the voice's second wave
            std::map<int, std::array<std::uint8_t, 64>> regs;
            std::map<int, std::array<std::array<std::uint8_t, 4>, 2>> stages;
            std::vector<int> order;
            auto asKeyed = regs;
            int select = 0, stage = 0, keyedAt = -1;
            const bool listen = velocity == 100;   // to the pitch envelope, to its end
            for (int frame = 0, quiet = 0; frame < 48000 * 8 && quiet < (listen ? 24000 : 20); ++frame) {
                board.runFrame(out);
                if (keyedAt >= 0) ++quiet;
                for (const ry30::Board::IoWrite& w : board.takeIoLog()) {
                    if (w.addr < 0x2c0 || w.addr >= 0x300) continue;
                    const int reg = w.addr & 0x3f;
                    if (reg == 0x0e) select = (select & 0xff) | w.data << 8;
                    else if (reg == 0x0f) select = (select & 0xff00) | w.data;
                    else if (reg == 0x02 || reg == 0x03) {
                        if (keyedAt < 0) {
                            keyedAt = frame;
                            asKeyed = regs;
                        }
                    } else if (reg >= 0x10 && reg < 0x3e) {
                        if (keyedAt < 0) {
                            if (std::find(order.begin(), order.end(), select) == order.end()) {
                                order.push_back(select);
                                regs[select] = {};
                                stages[select] = {};
                            }
                            regs[select][static_cast<std::size_t>(reg)] = w.data;
                            if (reg == 0x21) stage = w.data & 3;
                            if (reg == 0x22 || reg == 0x23) stages[select][static_cast<std::size_t>(reg - 0x22)][static_cast<std::size_t>(stage)] = w.data;
                        } else if (reg <= 0x11) {
                            quiet = 0;
                            if (!listen) continue;
                            const auto at = std::find(order.begin(), order.end(), select);
                            if (at == order.end()) return fail("a pitch for another channel");
                            const std::uint32_t since = static_cast<std::uint32_t>(frame - keyedAt);
                            const std::size_t ch = static_cast<std::size_t>(at - order.begin());
                            auto& now = regs[select];
                            now[static_cast<std::size_t>(reg)] = w.data;
                            if (reg == 0x11) {
                                if (voice.bends == 0) voice.firstBend = static_cast<std::uint32_t>(bends.size());
                                if (voice.bends == 0 || bends.back().frame != since) {
                                    bends.push_back({since, {0, 0}});
                                    ++voice.bends;
                                }
                                bends.back().pitch[ch] = static_cast<std::uint16_t>(now[0x10] << 8 | now[0x11]);
                            }
                        } else return fail("a write after the key-on that is no pitch");
                    }
                }
            }
            if (keyedAt < 0 || order.empty() || order.size() > 2) return fail("a voice that does not sound");
            for (std::size_t c = 0; c < order.size(); ++c) {
                const auto& r = asKeyed[order[c]];
                const auto& s = stages[order[c]];
                ry::Wave& to = voice.hits[velocity - 1][c];
                to.used = 1;
                std::copy_n(&r[0x10], 2, to.pitch);
                std::copy_n(&r[0x12], 12, to.wave);
                to.page = r[0x20];
                std::copy(s[0].begin(), s[0].end(), to.mode);
                std::copy(s[1].begin(), s[1].end(), to.control);
                std::copy_n(&r[0x2a], 2, to.cutoff);
                std::copy_n(&r[0x2c], 2, to.target);
                to.rate = r[0x2f];
                std::copy_n(&r[0x30], 8, to.eg);
                std::copy_n(&r[0x38], 4, to.level);
            }
        }
    }
    table->bends = static_cast<std::uint32_t>(bends.size());
    std::ofstream f(argv[4], std::ios::binary);
    f.write(reinterpret_cast<const char*>(table.get()), sizeof *table);
    f.write(reinterpret_cast<const char*>(bends.data()), static_cast<std::streamsize>(bends.size() * sizeof(ry::Bend)));
    f.close();
    if (!f) return fail("the table cannot be written");
    std::printf("capture: %d voices, %zu steps of pitch envelopes\n", ry::voices, bends.size());
    return 0;
}
