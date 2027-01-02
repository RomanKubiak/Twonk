// Every insert's own presets (cells/<name>/presets.txt) played through its cell, a bar of drums and a chord into each:
// the values are ones it has, in their range; what comes out is there, is finite and is not far louder than what went in.
// "./test_insert_sounds NAME..." plays only those, "-v" writes each preset's level.
#include "CELLS/CellHost.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr unsigned int frames = 256;
std::mutex talk;
int failures = 0, played = 0;
bool wordy = false;

struct Preset { std::string name; std::vector<std::pair<std::string, float>> values; };

std::vector<Preset> presetsOf(const std::string& cell)
{
    std::vector<Preset> out;
    std::string folder = cell;
    for (char& c : folder) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::ifstream in("../src/MIXER/" + folder + "/presets.txt");
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("preset ", 0) == 0) {
            out.push_back({line.substr(7), {}});
            continue;
        }
        std::istringstream f(line);
        std::string id;
        float v = 0;
        if (!out.empty() && f >> id >> v) out.back().values.emplace_back(id, v);
    }
    return out;
}

void music(std::vector<float>& l, std::vector<float>& r)
{
    unsigned dice = 5;
    double kick = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i) {
        const double t = static_cast<double>(i) / 48000.0, beat = std::fmod(t, 0.5), half = std::fmod(t, 0.25);
        kick = i % 24000 == 0 ? 0.0 : kick + 6.2831853 * (50.0 + 140.0 * std::exp(-beat * 40.0)) / 48000.0;
        dice = dice * 1664525u + 1013904223u;
        const double noise = static_cast<double>(dice >> 8) / 8388608.0 - 1.0;
        const double drums = 0.40 * std::sin(kick) * std::exp(-beat * 9.0) + 0.12 * noise * std::exp(-half * 50.0);
        const auto saw = [t](double hz) { return 2.0 * std::fmod(t * hz, 1.0) - 1.0; };
        l[i] = static_cast<float>(drums + 0.05 * (saw(220.0) + saw(277.2)));
        r[i] = static_cast<float>(drums + 0.05 * (saw(220.6) + saw(329.6)));
    }
}

double loudness(const std::vector<float>& l, const std::vector<float>& r, float& peak)
{
    double sum = 0.0;
    peak = 0.0f;
    for (std::size_t i = 0; i < l.size(); ++i) {
        if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {
            peak = INFINITY;
            return 0.0;
        }
        peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
        sum += static_cast<double>(l[i]) * static_cast<double>(l[i]) + static_cast<double>(r[i]) * static_cast<double>(r[i]);
    }
    return 10.0 * std::log10(sum / (2.0 * static_cast<double>(l.size())) + 1e-12);
}

void play(const std::string& cell, const std::string& program)
{
    std::ostringstream said;
    int bad = 0, count = 0;
    {
        CellHost host(cell, program, 0);
        for (int i = 0; i < 2000 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const auto d = std::make_unique<cell::Descriptor>();
        if (!host.live() || !host.descriptor(*d)) said << "  " << cell << ": does not start\n", ++bad;
        else {
            host.setSynchronous(true);
            std::vector<float> l0(48000 * 4 / frames * frames), r0(l0.size());
            music(l0, r0);
            float peak = 0.0f;
            const double before = loudness(l0, r0, peak);
            std::set<std::string> names;
            for (const Preset& p : presetsOf(cell)) {
                ++count;
                if (!names.insert(p.name).second) said << "  " << cell << ": two called " << p.name << "\n", ++bad;
                for (unsigned i = 0; i < d->paramCount; ++i) host.setParam(0, static_cast<int>(i), d->params[i].def);
                for (const auto& [id, v] : p.values) {
                    const int i = host.paramIndex(id);
                    if (i < 0 || v < d->params[i].min - 1e-4f || v > d->params[i].max + 1e-4f) said << "  " << cell << " " << p.name << ": " << id << " " << v << "\n", ++bad;
                    else host.setParam(0, i, v);
                }
                host.restartPipe(0);
                std::vector<float> l = l0, r = r0;
                double beat = 0.0;
                bool ok = true;
                const bool keyed = p.name.find("Another Track") != std::string::npos;   // the same music as the other track: without one these are silent
                for (std::size_t i = 0; i < l.size(); i += frames) {
                    cell::Transport t{};
                    t.beat = beat, t.tempo = 120.0, t.beatsPerFrame = 2.0 / 48000.0, t.frame = i, t.flags = cell::transportRunning;
                    CellHost::BlockOptions o;
                    o.deadlineNs = CellHost::nowNs() + 2000000000;
                    o.sidechain = keyed ? &l0[i] : nullptr;
                    ok = host.process(0, &l[i], &r[i], frames, t, o) && ok;
                    beat += t.beatsPerFrame * frames;
                }
                const double after = loudness(l, r, peak);
                char line[160];
                std::snprintf(line, sizeof line, "  %-14s %-34s %+6.1f dB, peak %.2f\n", cell.c_str(), p.name.c_str(), after - before, static_cast<double>(peak));
                const bool muted = cell == "tuner" && p.name.find("Muted") != std::string::npos;
                const bool fine = ok && std::isfinite(peak) && peak < 4.0f && after - before < 12.0 && (after - before > -24.0 || muted);
                if (!fine) ++bad;
                if (wordy || !fine) said << (fine ? "" : "BAD") << line;
            }
        }
    }
    const std::lock_guard<std::mutex> lock(talk);
    std::printf("%s%s: %d presets\n", said.str().c_str(), cell.c_str(), count);
    failures += bad, played += count;
}

}  // namespace

int main(int argc, char** argv)
{
    // the inserts with presets of their own whose tests do not play them (QUADRAVERB, JD-990 and LEX 224 have their ROMs')
    std::vector<std::pair<std::string, std::string>> cells;
    for (const char* name : {"filter", "eq", "comp", "drive", "plate", "stardust_lpd", "alienator", "vacmod", "tube2k2m", "drop", "grains", "tresonator", "glitch", "openrig", "tuner",
                             "spring", "bbd", "delay", "riot", "endless", "choruz", "tube2k2drive", "dingdong", "fcomp", "pulteq", "openfilter", "ps101", "comb", "resonator", "metasonix", "comp3630", "bbe362"})
        cells.emplace_back(name, "./" + std::string(name) + "_test");
    std::set<std::string> only;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "-v") == 0) wordy = true;
        else only.insert(argv[i]);
    if (!only.empty()) cells.erase(std::remove_if(cells.begin(), cells.end(), [&](const auto& c) { return !only.count(c.first); }), cells.end());
    std::size_t next = 0;
    std::vector<std::thread> hands;
    for (int h = 0; h < 6; ++h)
        hands.emplace_back([&] {
            for (;;) {
                std::size_t mine;
                {
                    const std::lock_guard<std::mutex> lock(talk);
                    if (next >= cells.size()) return;
                    mine = next++;
                }
                play(cells[mine].first, cells[mine].second);
            }
        });
    for (std::thread& h : hands) h.join();
    std::printf(failures ? "\n%d FAILED\n" : "\ntest_insert_sounds: all passed\n", failures);
    return failures ? 1 : 0;
}
