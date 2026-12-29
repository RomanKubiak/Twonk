/// @file main.cpp
/// @brief machina: a drum machine of sixteen tracks, each any of the drums in this folder (Machina.hpp: our own
///        models, tuned by ear and by measure against the Elektron Machinedrum, brain/tools/mdref) through the
///        track's effects (TrackEffects.hpp), to a stereo pair or one of four single outputs. No firmware, no samples.
///
/// The drums run at the 44.1 kHz they were measured at, whatever the core's rate. A step's own settings (Hit.hpp):
/// PITCH turns the drum's PTCH knob for the hit, as far as that takes it; DECAY and the filter go over the track.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

#include "runtime/BoardPlayer.hpp"
#include "Describe.hpp"
#include "Machina.hpp"
#include "TrackEffects.hpp"
#include "r100/core/resampler.h"

namespace {

using namespace ma;

class Unit {
public:
    static constexpr int outputs = channels, steps = 1;
    static double rate() { return static_cast<double>(machina::kRate); }

    Unit()
    {
        for (Lane& lane : lanes)
            for (int m = 0; m < modelCount; ++m) lane.drums[static_cast<std::size_t>(m)] = machina::makeDrum(models[m].machine);   // every one there is: none is made while it plays
    }
    void set(const float* values)
    {
        for (int t = 0; t < tracks; ++t) {
            Lane& lane = lanes[static_cast<std::size_t>(t)];
            const auto value = [&](int of, float low, float high) {
                const float v = values[at(t, of)];
                return std::isfinite(v) ? std::clamp(v, low, high) : low;
            };
            lane.model = static_cast<int>(std::lround(value(oModel, 0.0f, static_cast<float>(modelCount - 1))));
            for (int k = 0; k < 8; ++k) lane.knob[k] = value(oSynth + k, 0.0f, 127.0f);
            float effect[machina::Track::KnobCount];
            for (int e = 0; e < machina::Track::KnobCount; ++e) effect[e] = value(oEffect + e, 0.0f, 127.0f);
            if (!std::equal(effect, effect + machina::Track::KnobCount, lane.effect)) {
                std::copy(effect, effect + machina::Track::KnobCount, lane.effect);
                lane.track.set(effect);
            }
            const float angle = (value(oPan, -64.0f, 63.0f) + 64.0f) / 128.0f * 1.5707963f;
            lane.left = 1.41421356f * std::cos(angle);   // the middle is as loud as a single output
            lane.right = 1.41421356f * std::sin(angle);
            lane.out = static_cast<int>(std::lround(value(oOut, 0.0f, 4.0f)));
        }
    }
    bool hit(int note, int velocity, const hit::Shape& shape)
    {
        const int t = note - firstNote;
        if (t < 0 || t >= tracks) return false;
        Lane& lane = lanes[static_cast<std::size_t>(t)];
        const Model& model = models[lane.model];
        if (!lane.drums[static_cast<std::size_t>(lane.model)]) return false;
        float knob[8];
        std::copy(lane.knob, lane.knob + 8, knob);
        if (model.octave > 0.0f) knob[0] = std::clamp(knob[0] + shape.pitch / 12.0f * model.octave, 0.0f, 127.0f);
        lane.drum = lane.drums[static_cast<std::size_t>(lane.model)].get();
        lane.drum->hit(knob);
        lane.track.hit();
        lane.shape.start(shape, machina::kRate);
        const float v = static_cast<float>(velocity) / 100.0f;
        lane.level = v * v;
        lane.quiet = 0;
        return true;
    }
    void frame(float to[steps][outputs])
    {
        std::fill(to[0], to[0] + outputs, 0.0f);
        for (std::size_t t = 0; t < lanes.size(); ++t) {
            Lane& lane = lanes[t];
            if (!lane.drum) continue;
            float x = lane.track(lane.drum->next());
            if (lane.shape.active()) x = lane.shape.process(x);
            x *= lane.level;
            const float loud = std::fabs(x);
            lane.peak = std::max(lane.peak, loud);
            if (lane.out == 0) {
                to[0][0] += x * lane.left;
                to[0][1] += x * lane.right;
            } else to[0][1 + lane.out] += x;
            lane.quiet = loud < 1.0e-6f && !lane.drum->sounding() ? lane.quiet + 1 : 0;
            if (lane.quiet > 2048) lane.rest();
        }
    }
    bool busy() const
    {
        return std::any_of(lanes.begin(), lanes.end(), [](const Lane& l) { return l.drum != nullptr; });
    }
    static bool settled() { return true; }
    void rest()
    {
        for (Lane& lane : lanes) lane.rest();
    }
    /// @brief How loud track @p t has been since the last time.
    float peak(int t) { return std::exchange(lanes[static_cast<std::size_t>(t)].peak, 0.0f); }

private:
    struct Lane {
        std::array<std::unique_ptr<machina::Drum>, modelCount> drums;
        machina::Drum* drum = nullptr;   ///< The one that sounds.
        machina::Track track;
        hit::Voice shape;
        int model = 0, out = 0, quiet = 0;
        float knob[8] = {}, effect[machina::Track::KnobCount] = {};
        float level = 1.0f, left = 1.0f, right = 1.0f, peak = 0.0f;
        void rest()
        {
            drum = nullptr;
            track.clear();
        }
    };
    std::array<Lane, tracks> lanes;
};

class Cell final : public cell::Processor {
public:
    void prepare(float sampleRate) override { player.prepare(static_cast<double>(sampleRate)); }
    void reset() override { player.reset(); }
    void setParams(const float* values, int count) override
    {
        if (count < paramCount) return;
        player.unit.set(values);
        if (std::isfinite(values[pTrim])) player.setGain(outputGain * std::pow(10.0f, std::clamp(values[pTrim], -24.0f, 12.0f) / 20.0f));
    }
    void process(const cell::Io& io) override
    {
        player.process(io, [](int, int) {});
        for (int t = 0; t < tracks; ++t) meters[static_cast<std::size_t>(t)] = std::max(meters[static_cast<std::size_t>(t)], player.unit.peak(t));
    }
    void readMeters(float* values, int count) override
    {
        for (int t = 0; t < tracks && t < count; ++t) values[t] = meters[static_cast<std::size_t>(t)];
        meters.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const int v = static_cast<int>(std::lround(value)), of = (index - pTrack) % perTrack;
        if (index == pTrim) std::snprintf(to, size, "%+.1f dB", static_cast<double>(value));
        else if (of == oModel) std::snprintf(to, size, "%s", models[std::clamp(v, 0, modelCount - 1)].name);
        else if (of - oEffect == static_cast<int>(machina::Track::EqGain)) std::snprintf(to, size, "%+d", v - 64);
        else if (of == oPan) std::snprintf(to, size, v < 0 ? "L%d" : v > 0 ? "R%d" : "C", std::abs(v));
        else if (of != oOut) std::snprintf(to, size, "%d", v);
    }

private:
    board::Player<Unit, r100::Resampler> player;
    std::array<float, tracks> meters{};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Cell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
