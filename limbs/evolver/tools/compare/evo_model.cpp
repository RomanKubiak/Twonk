// evo_model: play a bench run's schedule.txt through the engine on the host, so that a change to the
// model is compared with the recording of the real unit without flashing the board (evo_sound.py model).
//
//   evo_model schedule.txt SECONDS LATE_MS out.raw     stereo 16-bit 48 kHz, LATE_MS late, as the recording is
//
//   g++ -O2 -std=c++17 -I../../include -o evo_model evo_model.cpp ../../src/*.cpp
#include "Config.hpp"
#include "Engine.hpp"
#include "FactoryPrograms.hpp"
#include "SysEx.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace evolver;

int main(int argc, char** argv)
{
    if (argc < 5) return std::fprintf(stderr, "usage: %s schedule.txt SECONDS LATE_MS out.raw\n", argv[0]), 2;
    struct Event { double ms; std::vector<std::uint8_t> msg; };
    std::vector<Event> events;
    std::ifstream in(argv[1]);
    for (std::string line; std::getline(in, line);) {
        std::istringstream s(line);
        Event e;
        int port = 0;
        s >> e.ms >> port;
        for (std::string b; s >> b;) e.msg.push_back(static_cast<std::uint8_t>(std::stoi(b, nullptr, 16)));
        if (port == 0) events.push_back(e);   // the Teensy's
    }
    static Engine engine;
    engine.init(48000.0f);
    static float loop[2][1600], delay[48000];
    engine.setVoiceMemory(0, loop[0], loop[1], 1600, delay, 48000);
    const double late = std::atof(argv[3]);
    const int blocks = static_cast<int>(std::atof(argv[2]) * 48000.0 / audioBlock);
    std::FILE* out = std::fopen(argv[4], "wb");
    std::size_t next = 0;
    int bank = 0;
    std::vector<float> l(audioBlock), r(audioBlock);
    std::vector<std::int16_t> pcm(2 * audioBlock);
    for (int b = 0; b < blocks; b++) {
        const double ms = b * audioBlock / 48.0 - late;
        for (; next < events.size() && events[next].ms <= ms; next++) {
            const auto& m = events[next].msg;
            std::uint8_t program[programByteCount] = {};
            std::uint8_t from = 0, slot = 0;
            int number = 0, value = 0;
            switch (m[0]) {
                case 0xF8: engine.sequencer().midiClock(); break;
                case 0xFA: engine.sequencer().midiStart(); break;
                case 0xFB: engine.sequencer().midiContinue(); break;
                case 0xFC: engine.sequencer().midiStop(); break;
                case 0x90: engine.noteOn(m[1], m[2]); break;
                case 0x80: engine.noteOff(m[1]); break;
                case 0xC0: engine.loadProgram(factoryProgram(bank, m[1])); break;
                case 0xB0:
                    if (m[1] == 32) bank = m[2];
                    if (m[1] == 120 || m[1] == 123) engine.allNotesOff();
                    break;
                case 0xF0:
                    if (parseProgramDump(m.data(), m.size(), program, &from, &slot)) engine.loadProgram(program);
                    else if (parseParameter(m.data(), m.size(), number, value) == 1) engine.setProgramParam(number, value);
                    break;
                default: break;
            }
        }
        engine.renderBlock(l.data(), r.data());
        for (int i = 0; i < audioBlock; i++) {
            pcm[2 * i] = static_cast<std::int16_t>(std::lround(l[i] * 32767.0f));
            pcm[2 * i + 1] = static_cast<std::int16_t>(std::lround(r[i] * 32767.0f));
        }
        std::fwrite(pcm.data(), 2, pcm.size(), out);
    }
    std::fclose(out);
    return 0;
}
