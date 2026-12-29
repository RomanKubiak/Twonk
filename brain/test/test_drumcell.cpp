// A drum hit from the core to a drum cell: its fields survive the trip over the MIDI ring
// (cell/Drum.hpp), a plain MIDI note still plays, and the drum cell runtime strikes each hit on its
// own frame and lets it go when its gate runs out, across blocks too (src/CELLS/runtime/Drum.hpp).
#include "runtime/Drum.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

/// A model that only remembers when things happened, by the frames it has rendered.
struct Witness {
    static constexpr int controlCount = 3;
    static constexpr bool gateWithHit = false;
    long long rendered = 0;
    std::vector<long long> hits, releases;
    std::vector<cell::DrumHit> struck;
    float controls[controlCount] = {};
    int blocks = 0;
    void prepare(unsigned int) {}
    void set(int c, float v) { controls[c] = v; }
    void block(double, bool) { ++blocks; }
    void hit(const cell::DrumHit& h) { hits.push_back(rendered); struck.push_back(h); }
    void release() { releases.push_back(rendered); }
    void silence() {}
    bool render(float* left, float* right, unsigned int frames)
    {
        for (unsigned int i = 0; i < frames; ++i) left[i] = right[i] = 0.5f;
        rendered += frames;
        return !hits.empty();
    }
};

struct Probe : cell::DrumProcessor<Witness> {
    Witness& model() { return synth; }
};

int main()
{
    // --- the fields, there and back ---
    {
        cell::DrumHit hit;
        hit.level = 0.5f;
        hit.pitch = -7.25f;
        hit.cutoff = 0.3f;
        hit.reso = -0.2f;
        hit.decay = 1.0f;
        hit.gate = 4800;
        cell::MidiEvent events[cell::maxDrumHitEvents];
        const int n = cell::encodeDrumHit(hit, 17, events);
        CHECK(n == 7);
        cell::DrumHitReader reader;
        cell::DrumHit got;
        int struck = 0;
        for (int i = 0; i < n; ++i) {
            CHECK(events[i].frame == 17);
            if (reader.take(events[i], got)) ++struck;
        }
        CHECK(struck == 1);
        CHECK(near(got.level, 0.5f, 1e-3f) && near(got.pitch, -7.25f, 0.01f) && near(got.cutoff, 0.3f, 1e-3f));
        CHECK(near(got.reso, -0.2f, 1e-3f) && near(got.decay, 1.0f, 1e-3f) && got.gate == 4800);

        // a hit at rest is a note-on alone, and the fields of the last one do not carry over
        cell::DrumHit rest;
        CHECK(cell::encodeDrumHit(rest, 0, events) == 1);
        CHECK(reader.take(events[0], got));
        CHECK(got.level == 1.0f && got.pitch == 0.0f && got.cutoff == 0.0f && got.gate == 0);
    }
    // --- a plain MIDI note: its velocity, its distance from the rest note ---
    {
        cell::DrumHitReader reader;
        cell::MidiEvent e{};
        e.bytes[0] = 0x99;
        e.bytes[1] = 64;
        e.bytes[2] = 100;
        cell::DrumHit got;
        CHECK(reader.take(e, got));
        CHECK(near(got.level, 100.0f / 127.0f, 1e-4f) && got.pitch == 4.0f);
    }
    // --- the runtime: struck on the frame, released when the gate runs out ---
    {
        Probe probe;
        probe.prepare(48000.0f);
        std::vector<std::atomic<float>> controls(cell::maxControls), states(cell::maxStates);
        controls[1].store(0.25f);
        std::vector<float> left(128), right(128);
        const auto block = [&](std::vector<cell::MidiEvent> midi) {
            cell::Io io{};
            io.out[0] = left.data();
            io.out[1] = right.data();
            io.frames = 128;
            io.midi = midi.data();
            io.midiCount = static_cast<unsigned int>(midi.size());
            io.transport.tempo = 120.0;
            io.controls = controls.data();
            io.states = states.data();
            probe.process(io);
        };
        std::vector<cell::MidiEvent> first(cell::maxDrumHitEvents);
        cell::DrumHit a;
        a.gate = 40;   // sent in steps of 16: 48
        first.resize(static_cast<std::size_t>(cell::encodeDrumHit(a, 37, first.data())));
        cell::DrumHit b;
        b.gate = 32;
        std::vector<cell::MidiEvent> second(cell::maxDrumHitEvents);
        second.resize(static_cast<std::size_t>(cell::encodeDrumHit(b, 120, second.data())));
        first.insert(first.end(), second.begin(), second.end());
        block(first);
        block({});
        const Witness& w = probe.model();
        CHECK(w.controls[1] == 0.25f && w.blocks == 2);
        CHECK(w.hits.size() == 2 && w.hits[0] == 37 && w.hits[1] == 120);
        CHECK(w.releases.size() == 2 && w.releases[0] == 37 + 48 && w.releases[1] == 128 + 24);
        CHECK(w.rendered == 256);
        CHECK(states[cell::stSounding].load() == 1.0f);
        CHECK(left[127] == 0.5f);
    }

    if (failures == 0) std::printf("test_drumcell: all passed\n");
    return failures == 0 ? 0 : 1;
}
