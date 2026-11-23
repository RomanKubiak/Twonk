// The CHIP slots: every chip makes a sound when played, falls silent when released, and what
// each costs, in a percent of one core at 48 kHz (with four notes held).
#include "ChipRack.hpp"

#include <algorithm>
#include <filesystem>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int fails = 0;
static void ck(const char* what, bool ok)
{
    std::printf("%-62s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) fails++;
}

static double rms(const std::vector<float>& l, const std::vector<float>& r)
{
    double s = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i) s += l[i] * l[i] + r[i] * r[i];
    return std::sqrt(s / (2.0 * static_cast<double>(l.size())));
}

int main(int argc, char** argv)
{
    const bool bench = argc > 1 && std::strcmp(argv[1], "--bench") == 0;
    constexpr unsigned rate = 48000, block = 256;
    // the ROMs (the speech chips, the ESQ-1), and a fresh folder for the ESQ-1's memory
    std::filesystem::remove_all("/tmp/groovecan-test-chip");
    std::filesystem::create_directories("/tmp/groovecan-test-chip");
    chip::setFolders("../../resources/roms", "/tmp/groovecan-test-chip");
    ChipRack rack;
    rack.setSampleRate(rate);
    std::vector<float> l(block), r(block), all, allR;
    for (int t = 1; t < static_cast<int>(chip::Type::count); ++t) {
        const chip::Type type = static_cast<chip::Type>(t);
        if (type == chip::Type::esq1) continue;   // a whole machine: tested on its own below
        rack.setType(0, type);
        const std::vector<int> values = chip::presetValues(type, 0);
        for (std::size_t i = 0; i < values.size(); ++i) rack.setParam(0, static_cast<int>(i), values[i]);
        const int keys[4] = {48, 55, 60, 64};
        for (int k : keys) rack.note(0, k, 110);
        // half a second held, timed
        all.clear();
        allR.clear();
        const auto t0 = std::chrono::steady_clock::now();
        const unsigned blocks = (bench ? 4 * rate : rate / 2) / block;
        for (unsigned b = 0; b < blocks; ++b) {
            rack.render(0, l.data(), r.data(), block);
            all.insert(all.end(), l.begin(), l.end());
            allR.insert(allR.end(), r.begin(), r.end());
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        const double audio = static_cast<double>(blocks * block) / rate;
        const double held = rms(all, allR);
        bool finite = true;
        for (float x : all) finite = finite && std::isfinite(x);
        // released: two seconds for the tails, then the last quarter second should be quiet
        for (int k : keys) rack.note(0, k, 0);
        std::vector<float> tail, tailR;
        for (unsigned b = 0; b < 2 * rate / block; ++b) {
            rack.render(0, l.data(), r.data(), block);
            tail.insert(tail.end(), l.begin(), l.end());
            tailR.insert(tailR.end(), r.begin(), r.end());
        }
        const std::size_t q = rate / 4;
        const double after = rms(std::vector<float>(tail.end() - static_cast<long>(q), tail.end()),
                                 std::vector<float>(tailR.end() - static_cast<long>(q), tailR.end()));
        char line[160];
        std::snprintf(line, sizeof line, "%-10s plays (rms %.3f), cost %.2f%% of a core", chip::typeName(type), held, 100.0 * seconds / audio);
        ck(line, finite && held > 0.003 && held < 1.5);
        std::snprintf(line, sizeof line, "%-10s falls silent when released (rms %.4f)", chip::typeName(type), after);
        ck(line, after < held * 0.1 + 1e-4);
    }
    // every preset of every chip makes a sound
    for (int t = 1; t < static_cast<int>(chip::Type::count); ++t) {
        const chip::Type type = static_cast<chip::Type>(t);
        if (type == chip::Type::esq1) continue;
        const int count = static_cast<int>(chip::presets(type).size());
        int silent = 0;
        std::string which;
        for (int pr = 0; pr < count; ++pr) {
            ChipRack one;
            one.setSampleRate(rate);
            one.setType(0, type);
            const std::vector<int> values = chip::presetValues(type, pr);
            for (std::size_t i = 0; i < values.size(); ++i) one.setParam(0, static_cast<int>(i), values[i]);
            one.note(0, 60, 110);
            all.clear();
            allR.clear();
            for (unsigned b = 0; b < rate * 3 / 10 / block; ++b) {
                one.render(0, l.data(), r.data(), block);
                all.insert(all.end(), l.begin(), l.end());
                allR.insert(allR.end(), r.begin(), r.end());
            }
            if (!(rms(all, allR) > 0.001)) ++silent, which += std::string(" ") + chip::presets(type)[static_cast<std::size_t>(pr)].name;
        }
        char line[200];
        std::snprintf(line, sizeof line, "%-10s every preset sounds (%d)%s", chip::typeName(type), count, which.c_str());
        ck(line, silent == 0);
    }

    // the ESQ-1: its OS should boot (the display shows something), then play a chord
    {
        ChipRack esq;
        esq.setSampleRate(rate);
        esq.setType(0, chip::Type::esq1);
        const auto t0 = std::chrono::steady_clock::now();
        for (unsigned b = 0; b < 4 * rate / block; ++b) esq.render(0, l.data(), r.data(), block);   // four seconds to boot
        const double bootCost = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4.0;
        chip::Chip::PanelText text;
        const chip::Chip* machine = esq.chip(0);
        const bool shows = machine && machine->panelText(text) && std::string(text.text[0]).find_first_not_of(' ') != std::string::npos;
        std::printf("  ESQ-1 display: [%s]\n                 [%s]\n", text.text[0], text.text[1]);
        ck("ESQ-1 boots its OS (the display shows text)", shows);
        for (int k : {48, 55, 60, 64}) esq.note(0, k, 110);
        all.clear();
        allR.clear();
        for (unsigned b = 0; b < rate / block; ++b) {
            esq.render(0, l.data(), r.data(), block);
            all.insert(all.end(), l.begin(), l.end());
            allR.insert(allR.end(), r.begin(), r.end());
        }
        char line[160];
        std::snprintf(line, sizeof line, "ESQ-1 plays a chord over MIDI (rms %.3f), cost %.1f%% of a core", rms(all, allR), 100.0 * bootCost);
        ck(line, rms(all, allR) > 0.002);
        // a bank written into its memory, and an edit of one program heard
        std::vector<unsigned char> progs;
        machine->programs(progs);
        ck("ESQ-1 programs can be read (INT 1 is PIANO1)", progs.size() == 40 * 102 && std::string(progs.begin(), progs.begin() + 6) == "PIANO1");
        const auto oneNote = [&] {   // a note's loudness, both channels, then let go
            for (int k : {48, 55, 60, 64}) esq.note(0, k, 0);
            for (unsigned b = 0; b < rate * 2 / block; ++b) esq.render(0, l.data(), r.data(), block);
            esq.note(0, 60, 110);
            all.clear();
            allR.clear();
            for (unsigned b = 0; b < rate / block; ++b) {
                esq.render(0, l.data(), r.data(), block);
                all.insert(all.end(), l.begin(), l.end());
                allR.insert(allR.end(), r.begin(), r.end());
            }
            esq.note(0, 60, 0);
            return rms(all, allR);
        };
        const double before = oneNote();
        std::vector<unsigned char> renamed(progs.begin(), progs.begin() + 102);
        std::copy_n("GROOVE", 6, renamed.begin());
        renamed[89] = static_cast<unsigned char>(renamed[89] & 0x80);   // the filter shut
        esq.chip(0)->writePrograms(0, renamed, 0);
        for (unsigned b = 0; b < rate / 2 / block; ++b) esq.render(0, l.data(), r.data(), block);
        machine->programs(progs);
        ck("ESQ-1 takes a program written into its memory", std::string(progs.begin(), progs.begin() + 6) == "GROOVE");
        const double after = oneNote();
        std::snprintf(line, sizeof line, "ESQ-1 plays the edit (filter shut: rms %.4f, was %.4f)", after, before);
        ck(line, after < before * 0.5);
    }
    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
