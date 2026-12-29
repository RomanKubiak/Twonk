/// @file main.cpp
/// @brief tuner: the TUNER inserts - a tuner for a guitar or a bass (Detector.hpp) as a cell. The
///        sound passes untouched, or is muted while tuning. The cell says only what it hears, in
///        Hz; the tunings, and what is flat or sharp, are the panel's (panel.lua).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <memory>

#include "runtime/Cell.hpp"
#include "Detector.hpp"

namespace {

enum ParamId { pTuning, pString, pA4, pMute, paramCount };
/// @brief The tunings; their strings' notes are in panel.lua. Sessions keep them by number: new ones go at
///        the end of both. More than an option holds (cell::maxOptions), so the value is a whole number.
constexpr const char* tunings[] = {"CHROMATIC", "STANDARD", "HALF DOWN", "FULL DOWN", "DROP D", "DROP C", "OPEN G",
                                   "OPEN D",    "OPEN E",   "DADGAD",    "7 STRING",  "BASS 4", "BASS 5"};
constexpr int tuningCount = static_cast<int>(std::size(tunings));

enum MeterId { mFreq, mClarity, mIn, meterCount };

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "tuner");
    d.instances = 1;
    cell::setCategory(d, "tuner");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addParam(d, "tuning", "TUNING", "TUNER", 0.0f, static_cast<float>(tuningCount - 1), 1.0f);
    cell::addOption(d, "string", "STRING", "TUNER", {"AUTO", "1", "2", "3", "4", "5", "6", "7"}, 0);
    cell::addParam(d, "a4", "A4", "TUNER", 415.0f, 466.0f, 440.0f);
    cell::addOption(d, "mute", "MUTE", "TUNER", {}, 0, cell::toggle);
    cell::addMeter(d, "freq", cell::level);      // Hz, 0 for none
    cell::addMeter(d, "clarity", cell::level);
    cell::addMeter(d, "in", cell::level);
}

class Unit final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        ear.prepare(sampleRate);
        step = 1.0f / (0.010f * (sampleRate > 0.0f ? sampleRate : 48000.0f));
        fresh = true;
    }
    void reset() override
    {
        ear.reset();
        fresh = true;
    }
    void setParams(const float* values, int count) override
    {
        if (count > pMute) muted = values[pMute] > 0.5f;
    }
    void process(const cell::Io& io) override
    {
        ear.process(io.in[0], io.in[1], io.frames);
        const float to = muted ? 0.0f : 1.0f;
        if (fresh) gain = to;
        fresh = false;
        for (unsigned int i = 0; i < io.frames; ++i) {
            level = std::max(level, std::max(std::fabs(io.in[0][i]), std::fabs(io.in[1][i])));
            if (gain != to) gain = std::clamp(gain + (to > gain ? step : -step), 0.0f, 1.0f);
            for (unsigned int c = 0; c < 2; ++c) io.out[c][i] = gain == 1.0f ? io.in[c][i] : gain * io.in[c][i];
        }
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mFreq] = ear.frequency();
        m[mClarity] = ear.clarity();
        m[mIn] = level;
        level = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index == pA4) std::snprintf(out, size, "%.0f Hz", static_cast<double>(value));
        else if (index == pTuning) std::snprintf(out, size, "%s", tunings[std::clamp(static_cast<int>(std::lround(value)), 0, tuningCount - 1)]);
        else cell::Processor::paramText(index, value, out, size);
    }

private:
    tuner::Detector ear;
    bool muted = false, fresh = true;
    float gain = 1.0f, step = 1.0f, level = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
