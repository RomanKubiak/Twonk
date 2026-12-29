#include "NijimonBell.hpp"

#include "dsp/CowbellModel.h"

#include <algorithm>
#include <cmath>
#include <new>

void NijimonBell::prepare(unsigned int sampleRate)
{
    rate = std::max(1000u, sampleRate);
    engine.prepare(static_cast<double>(rate));
    engine.setParameters(values());
    ringing = 0;
}

void NijimonBell::set(int index, float value)
{
    if (index < 0 || index >= controlCount || !std::isfinite(value)) return;
    controls[index] = index == tune ? std::clamp(value, -24.0f, 24.0f) : std::clamp(value, 0.0f, 1.0f);
    if (index != tune) engine.setParameters(values());
}

nb::ParameterValues NijimonBell::values() const
{
    nb::ParameterValues v;
    v.bite = controls[bite];
    v.decay = controls[decay];
    v.tone = controls[tone];
    v.drive = controls[drive];
    v.gain = controls[gain];
    return v;
}

void NijimonBell::hit(const cell::DrumHit& h)
{
    // the hit's own movement, for this hit alone: a voice takes its values as it is struck
    nb::ParameterValues v = values();
    v.tone = std::clamp(v.tone + 0.5f * h.cutoff, 0.0f, 1.0f);
    v.decay = std::clamp(v.decay + 0.5f * h.decay, 0.0f, 1.0f);
    v.bite = std::clamp(v.bite + 0.5f * h.reso, 0.0f, 1.0f);
    engine.setParameters(v);
    const int note = nb::cowbell::kClassicRootMidi + static_cast<int>(std::lround(controls[tune] + h.pitch));
    engine.noteOn(note, std::clamp(h.level, 0.0f, 1.0f));
    engine.setParameters(values());
    ringing = static_cast<unsigned int>((nb::cowbell::kMaxAgeSeconds + 0.05f) * static_cast<float>(rate));
}

void NijimonBell::silence()
{
    // its voices have no stop of their own: a fresh engine (no allocation, the same storage)
    engine.~CowbellEngine();
    new (&engine) nb::CowbellEngine();
    engine.prepare(static_cast<double>(rate));
    engine.setParameters(values());
    ringing = 0;
}

bool NijimonBell::render(float* left, float* right, unsigned int frames)
{
    if (ringing == 0) return false;
    engine.render(left, right, static_cast<int>(frames));
    ringing = frames >= ringing ? 0 : ringing - frames;
    return true;
}
