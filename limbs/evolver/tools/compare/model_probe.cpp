// model_probe: render the Teensy engine on the host with a program and parameter changes, the
// way evo_compare.py plays the hardware, and print the left output's level and pitch - to tune
// the model against the measurements without flashing.
//
//   model_probe PROGRAM.hex NOTE [param=value ...]
//
// PROGRAM.hex: the 192 program bytes as hex (evo_compare.py's base program). Prints
// "rms_db freq_hz" over 0.3 - 0.9 s of a held note.
//
//   g++ -O2 -std=c++17 -I../../include -o model_probe model_probe.cpp ../../src/*.cpp
#include "Config.hpp"
#include "Engine.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace evolver;

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s PROGRAM.hex NOTE [param=value ...]\n", argv[0]);
        return 2;
    }
    std::ifstream in(argv[1]);
    std::vector<std::uint8_t> program;
    std::string tok;
    while (in >> tok) program.push_back(static_cast<std::uint8_t>(std::stoi(tok, nullptr, 16)));
    if (program.size() < 192) {
        std::fprintf(stderr, "need 192 bytes, got %zu\n", program.size());
        return 1;
    }
    const float fs = 48000.0f;
    static Engine engine;
    engine.init(fs);
    // each voice its loop and delay memory, as the Teensy gives them
    static float loopL[voiceCount][1600], loopR[voiceCount][1600], delayMem[voiceCount][48000];
    for (int v = 0; v < voiceCount; v++) engine.setVoiceMemory(v, loopL[v], loopR[v], 1600, delayMem[v], 48000);
    engine.loadProgram(program.data());
    for (int i = 3; i < argc; i++) {
        const std::string a = argv[i];
        const auto eq = a.find('=');
        if (eq != std::string::npos) engine.setProgramParam(std::atoi(a.substr(0, eq).c_str()), std::atoi(a.substr(eq + 1).c_str()));
    }
    engine.noteOn(static_cast<std::uint8_t>(std::atoi(argv[2])), 100);
    if (const char* blip = std::getenv("PROBE_BLIP")) {   // a short note, then the level every 10 ms
        const int on = static_cast<int>(std::atof(blip) * 0.001f * fs / audioBlock);
        std::vector<float> bl(audioBlock), br(audioBlock), all;
        for (int b = 0; b < static_cast<int>(1.4f * fs / audioBlock); b++) {
            if (b == on) engine.noteOff(static_cast<std::uint8_t>(std::atoi(argv[2])));
            engine.renderBlock(bl.data(), br.data());
            all.insert(all.end(), bl.begin(), bl.end());
        }
        const int frame = static_cast<int>(0.01f * fs);
        for (std::size_t i = 0; i + frame <= all.size(); i += frame) {
            double e = 0;
            for (int k = 0; k < frame; k++) e += static_cast<double>(all[i + k]) * all[i + k];
            std::printf("%.0f ", 10.0 * std::log10(e / frame + 1e-14));
        }
        std::puts("");
        return 0;
    }
    std::vector<float> l(audioBlock), r(audioBlock), out;
    const char* len = std::getenv("PROBE_SECONDS");   // the note's length (default 0.9 s); measured from 0.3 s
    const float seconds = len ? static_cast<float>(std::atof(len)) : 0.9f;
    const int blocks = static_cast<int>(seconds * fs / audioBlock);
    for (int b = 0; b < blocks; b++) {
        engine.renderBlock(l.data(), r.data());
        const bool right = std::getenv("PROBE_RIGHT") != nullptr;   // the right output instead
        out.insert(out.end(), right ? r.begin() : l.begin(), right ? r.end() : l.end());
    }
    const std::size_t a = static_cast<std::size_t>((len ? seconds - 0.6f : 0.3f) * fs);
    if (std::getenv("PROBE_DC") == nullptr) {   // the outputs are AC coupled: what reaches a recording
        double mean = 0;
        for (std::size_t i = a; i < out.size(); i++) mean += out[i];
        mean /= static_cast<double>(out.size() - a);
        for (std::size_t i = a; i < out.size(); i++) out[i] -= static_cast<float>(mean);
    }
    double sum = 0;
    int crossings = 0;
    for (std::size_t i = a; i < out.size(); i++) {
        sum += static_cast<double>(out[i]) * out[i];
        if (i > a && (out[i - 1] < 0.0f) != (out[i] < 0.0f)) crossings++;
    }
    const double n = static_cast<double>(out.size() - a);
    const double rms = std::sqrt(sum / n);
    // the spectral centroid over 4096 samples (a plain DFT on the bins up to 16 kHz, Hann window),
    // above 30 Hz as evo_compare.py measures it
    const int N = 4096;
    double num = 0, den = 0;
    if (out.size() - a >= static_cast<std::size_t>(N)) {
        for (int k = static_cast<int>(30.0 * N / fs) + 1; k < static_cast<int>(16000.0 * N / fs); k++) {
            double re = 0, im = 0;
            for (int i = 0; i < N; i++) {
                const double w = 0.5 - 0.5 * std::cos(6.283185307 * i / (N - 1));
                const double ph = 6.283185307 * k * i / N;
                re += out[a + i] * w * std::cos(ph);
                im -= out[a + i] * w * std::sin(ph);
            }
            const double pw = re * re + im * im;
            num += pw * k * fs / N;
            den += pw;
        }
    }
    float peak = 0.0f;   // the crest factor: 1.0 a square, 1.41 a sine, 1.73 a saw
    for (std::size_t i = a; i < out.size(); i++) peak = std::fmax(peak, std::fabs(out[i]));
    std::printf("%.1f %.0f %.0f %.2f\n", 20.0 * std::log10(rms + 1e-12), crossings / 2.0 / (n / fs), den > 0 ? num / den : 0.0,
                rms > 0 ? peak / rms : 0.0);
    return 0;
}
