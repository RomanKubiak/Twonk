/// @file main.cpp
/// @brief OPENFILTER: an equalizer of sixteen bands, each of which can move with the music, after OpenFilter
///        (AGPL-3.0-or-later, so this program is too: README.md). The sound is upstream's engine; this file is the cell
///        round it: the values, the sidechain, and the pictures (Picture.hpp).

#include "Picture.hpp"

#include "Cell.hpp"
#include "dsp/Engine.h"

#include <pthread.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

namespace {

using openfilter::bands;
using openfilter::hzOf;

constexpr const char* shapes[of::kNumShapes] = {"BELL", "LOW SHELF", "HIGH SHELF", "LOW CUT", "HIGH CUT", "NOTCH", "BAND PASS", "TILT SHELF", "FLAT TILT", "ALL PASS"};
constexpr const char* slopes[of::kNumSlopes] = {"6", "12", "18", "24", "30", "36", "48", "72", "96", "WALL"};

// The values. What the core can modulate comes first (cell::modParams, 64): each band's frequency, gain and Q, the
// unit's own, and the first bands' switches. What changes the delay is not among them.
enum Unit : int { uScale = 3 * bands, uOutput, uBalance, uOn };
enum Own : int { oShape, oSlope, oPlace, oDynamic, oRange, oThreshold, oRatio, oKnee, oAttack, oRelease, oAuto, oTrigger, oKey, oMode, ownCount };
constexpr int firstOwn = uOn + bands;
enum Last : int { lQuality = firstOwn + bands * ownCount, lLength, lLookahead, lLevel, lInvert, lDelta, lListen, lBand, valueCount };

enum Meter : int { mIn, mOut, mDelay, mLoad, mAuto, mCurve, mSplit, mDynamic, meterCount = mDynamic + bands };

// Values that are heard by ratios are kept as 0 to 1 over their range, so that a knob and an LFO move them so.
struct Ratio { double from, upto; };
constexpr Ratio q{0.1, 40.0}, compress{1.0, 100.0}, attack{0.05, 500.0}, release{5.0, 5000.0};
double valueOf(Ratio r, float share) { return r.from * std::pow(r.upto / r.from, std::clamp(static_cast<double>(share), 0.0, 1.0)); }
float shareOf(Ratio r, double value) { return static_cast<float>(std::log(value / r.from) / std::log(r.upto / r.from)); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "OPENFILTER");
    cell::setAudio(d, 4, 2, 2, 1);
    cell::setMidi(d, cell::midiKnobs, 0);
    cell::setCategory(d, "equalizer");
    const auto name = [](int b, const char* what) { return "b" + std::to_string(b + 1) + "." + what; };
    const auto label = [](int b, const char* what) { return std::to_string(b + 1) + " " + what; };
    const auto group = [](int b) { return "BAND " + std::to_string(b + 1); };
    for (int b = 0; b < bands; ++b) {
        cell::addParam(d, name(b, "freq").c_str(), label(b, "FREQ").c_str(), group(b).c_str(), 0, 1, (static_cast<float>(b) + 1.0f) / (bands + 1.0f));
        cell::addParam(d, name(b, "gain").c_str(), label(b, "GAIN").c_str(), group(b).c_str(), -30, 30, 0);
        cell::addParam(d, name(b, "q").c_str(), label(b, "Q").c_str(), group(b).c_str(), 0, 1, shareOf(q, 1.0));
    }
    cell::addParam(d, "scale", "SCALE", "UNIT", -200, 200, 100);
    cell::addParam(d, "output", "OUTPUT", "UNIT", -36, 36, 0);
    cell::addParam(d, "balance", "BALANCE", "UNIT", -1, 1, 0);
    for (int b = 0; b < bands; ++b) cell::addOption(d, name(b, "on").c_str(), label(b, "BAND").c_str(), group(b).c_str(), {"FREE", "ON", "OFF"}, 0);
    for (int b = 0; b < bands; ++b) {
        const std::string g = group(b);
        const auto knob = [&](const char* id, const char* text, float from, float upto, float def) { cell::addParam(d, name(b, id).c_str(), label(b, text).c_str(), g.c_str(), from, upto, def); };
        const auto option = [&](const char* id, const char* text, std::initializer_list<const char*> names, int def) { cell::addOption(d, name(b, id).c_str(), label(b, text).c_str(), g.c_str(), names, def); };
        knob("shape", "SHAPE", 0, of::kNumShapes - 1, 0);
        knob("slope", "SLOPE", 0, of::kNumSlopes - 1, 1);
        option("place", "PLACE", {"STEREO", "LEFT", "RIGHT", "MID", "SIDE"}, 0);
        option("dynamic", "DYNAMIC", {"STILL", "DYNAMIC", "SPECTRAL"}, 0);
        knob("range", "RANGE", -30, 30, 0);
        knob("threshold", "THRESHOLD", -90, 0, -30);
        knob("ratio", "RATIO", 0, 1, shareOf(compress, 3.0));
        knob("knee", "KNEE", 0, 24, 6);
        knob("attack", "ATTACK", 0, 1, shareOf(attack, 10.0));
        knob("release", "RELEASE", 0, 1, shareOf(release, 120.0));
        option("auto", "AUTO", {"FIXED", "AUTO"}, 1);
        option("trigger", "TRIGGER", {"ABOVE", "BELOW"}, 0);
        option("key", "KEY", {"OWN", "SIDECHAIN"}, 0);
        option("mode", "JUDGE", {"LEVEL", "RESONANCE"}, 1);
    }
    cell::addOption(d, "quality", "QUALITY", "UNIT", {"ZERO DELAY", "NATURAL", "LINEAR"}, 0);
    cell::addOption(d, "length", "LENGTH", "UNIT", {"LOW", "MEDIUM", "HIGH", "VERY HIGH", "MAX"}, 1);
    cell::addOption(d, "lookahead", "LOOKAHEAD", "UNIT", {"OFF", "2 MS", "5 MS", "10 MS"}, 0);
    cell::addOption(d, "level", "AUTO LEVEL", "UNIT", {"OFF", "CURVE", "LOUDNESS"}, 0);
    cell::addOption(d, "invert", "INVERT", "UNIT", {}, 0, cell::toggle);
    cell::addOption(d, "delta", "DELTA", "UNIT", {}, 0, cell::toggle);
    cell::addParam(d, "listen", "LISTEN", "UNIT", 0, bands, 0);
    cell::addParam(d, "band", "BAND", "UNIT", 1, bands, 1);   // the one in hand on the panel
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "delay", cell::latest);   // ms
    cell::addMeter(d, "load", cell::latest);    // % of a block's time
    cell::addMeter(d, "auto", cell::latest);    // what AUTO LEVEL adds, dB
    cell::addMeter(d, "curve", cell::latest);   // moves with each new curve
    cell::addMeter(d, "split", cell::latest);   // 1: left and right differ, 2: mid and side, 3: both
    for (int b = 0; b < bands; ++b) cell::addMeter(d, ("dynamic" + std::to_string(b + 1)).c_str(), cell::latest);   // dB a band is moved by
}

/// @brief Denormals to zero on this thread: a filter's tail ends in them.
void flushDenormals()
{
#if defined(__aarch64__)
    std::uint64_t r = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(r));
    __asm__ volatile("msr fpcr, %0" : : "r"(r | (1ull << 24)));
#elif defined(__x86_64__)
    __builtin_ia32_ldmxcsr(__builtin_ia32_stmxcsr() | 0x8040u);
#endif
}

class Equalizer final : public cell::Processor {
public:
    Equalizer()
    {
        const auto d = std::make_unique<cell::Descriptor>();
        describe(*d);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = d->params[i].def;
        resolve();
    }

    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0f;
        // The engine starts a thread that works out LINEAR's kernels, and it inherits whose child it is: from a thread of
        // normal priority and with a small stack, as this may be the realtime one and every page is kept in memory.
        std::thread([this] {
            sched_param normal{};
            pthread_setschedparam(pthread_self(), SCHED_OTHER, &normal);
            pthread_attr_t small, was;
            pthread_attr_init(&small), pthread_attr_init(&was);
            pthread_getattr_default_np(&was);
            pthread_attr_setstacksize(&small, 512 * 1024);
            pthread_setattr_default_np(&small);
            engine.prepare(static_cast<double>(rate), cell::maxFrames, 2);
            pthread_setattr_default_np(&was);
            pthread_attr_destroy(&small), pthread_attr_destroy(&was);
        }).join();
        response.prepare(static_cast<double>(rate));
        spectrum->prepare(static_cast<double>(rate));
        ownDrawn = false;
    }
    void reset() override
    {
        engine.reset();
        spectrum->clear();
    }
    void setParams(const float* values, int count) override
    {
        const auto n = static_cast<std::size_t>(std::min<int>(count, valueCount));
        if (std::equal(values, values + n, v.begin())) return;
        std::copy_n(values, n, v.begin());
        resolve();
    }

    void process(const cell::Io& io) override
    {
        const auto began = std::chrono::steady_clock::now();
        flushDenormals();
        const auto n = static_cast<int>(io.frames);
        if (n <= 0) return;
        for (int c = 0; c < 4; ++c)   // one bad sample would stay in a filter
            for (int i = 0; i < n; ++i) {
                const float x = io.in[c][i];
                sound[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)] = std::isfinite(x) ? std::clamp(static_cast<double>(x), -16.0, 16.0) : 0.0;
            }
        if (seen()) spectrum->take(io.in[0], io.in[1], false, n);
        double* const own[2] = {sound[0].data(), sound[1].data()};
        const double* const key[2] = {sound[2].data(), sound[3].data()};
        for (std::size_t c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) in = std::max(in, static_cast<float>(std::fabs(own[c][i])));
        engine.process(own, 2, n, set, key, 2);
        for (std::size_t c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                const float x = static_cast<float>(own[c][i]);
                io.out[c][i] = x, out = std::max(out, std::fabs(x));
            }
        if (seen()) spectrum->take(io.out[0], io.out[1], true, n);
        const std::chrono::duration<float> took = std::chrono::steady_clock::now() - began;
        load += (100.0f * took.count() * rate / static_cast<float>(n) - load) * std::min(1.0f, static_cast<float>(n) / rate);   // over a second
    }
    void after() override { look(3); }
    bool idle() override
    {
        load *= 0.9f;
        return look(bands);
    }

    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mIn] = in, m[mOut] = out;
        in = out = 0.0f;
        m[mDelay] = 1000.0f * static_cast<float>(engine.latencySamples()) / rate;
        m[mLoad] = load, m[mAuto] = engine.autoGainDb(), m[mCurve] = static_cast<float>(drawn), m[mSplit] = static_cast<float>(split);
        for (int b = 0; b < bands; ++b) m[mDynamic + b] = engine.dynamicGainDb(b);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const auto say = [&](const char* how, double x) { std::snprintf(to, size, how, x); };
        const auto hertz = [&](double f) { f < 1000.0 ? say(f < 100.0 ? "%.1f HZ" : "%.0f HZ", f) : say("%.2f KHZ", f / 1000.0); };
        const auto time = [&](double ms) { ms < 9.995 ? say("%.2f MS", ms) : ms < 1000.0 ? say("%.0f MS", ms) : say("%.2f S", ms / 1000.0); };
        if (index < uScale) {
            if (index % 3 == 0) hertz(hzOf(static_cast<double>(value)));
            else if (index % 3 == 1) say("%+.1f DB", static_cast<double>(value));
            else say("%.2f", valueOf(q, value));
        } else if (index == uScale) say("%.0f %%", static_cast<double>(value));
        else if (index == uOutput) say("%+.1f DB", static_cast<double>(value));
        else if (index == uBalance) std::fabs(value) < 0.005f ? static_cast<void>(std::snprintf(to, size, "MIDDLE")) : say(value < 0.0f ? "L %.0f" : "R %.0f", 100.0 * std::fabs(static_cast<double>(value)));
        else if (index >= firstOwn && index < lQuality) {
            const int b = (index - firstOwn) / ownCount, whole = static_cast<int>(std::lround(value));
            switch ((index - firstOwn) % ownCount) {
            case oShape: std::snprintf(to, size, "%s", shapes[std::clamp(whole, 0, of::kNumShapes - 1)]); break;
            case oSlope: std::snprintf(to, size, whole < of::kNumSlopes - 1 ? "%s DB/OCT" : "%s", slopes[std::clamp(whole, 0, of::kNumSlopes - 1)]); break;
            case oRange: say("%+.1f DB", static_cast<double>(value)); break;
            case oKnee: say("%.1f DB", static_cast<double>(value)); break;
            case oThreshold:   // SPECTRAL by RESONANCE: so far over what is round it; AUTO: from how loud it is on the whole
                if (own(b, oDynamic) >= 1.5f && own(b, oMode) >= 0.5f) say("%.1f DB OVER", (static_cast<double>(value) + 90.0) / 90.0 * 24.0);
                else own(b, oAuto) >= 0.5f ? say("AVG %+.1f DB", (static_cast<double>(value) + 90.0) / 1.5 - 30.0) : say("%.1f DB", static_cast<double>(value));
                break;
            case oRatio: valueOf(compress, value) > 99.0 ? static_cast<void>(std::snprintf(to, size, "INF:1")) : say("%.1f:1", valueOf(compress, value)); break;
            case oAttack: time(valueOf(attack, value)); break;
            case oRelease: time(valueOf(release, value)); break;
            default: break;
            }
        } else if (index == lListen) std::lround(value) == 0 ? static_cast<void>(std::snprintf(to, size, "OFF")) : say("BAND %.0f", static_cast<double>(value));
        else if (index == lBand) say("%.0f", static_cast<double>(value));
    }
    /// A band's words hang together, no other's with them: there are 290 values.
    int wordsWith(int index) const override { return index >= firstOwn && index < lQuality ? 1 + (index - firstOwn) / ownCount : 20 + index; }

private:
    float own(int band, int what) const { return v[static_cast<std::size_t>(firstOwn + band * ownCount + what)]; }

    void resolve()
    {
        const auto whole = [](float x, int most) { return std::clamp(static_cast<int>(std::lround(x)), 0, most); };
        const auto unit = [&](int i) { return v[static_cast<std::size_t>(i)]; };
        for (int b = 0; b < bands; ++b) {
            of::BandParams& p = set.bands[static_cast<std::size_t>(b)];
            const int state = whole(unit(uOn + b), 2);
            p.used = state != 0, p.on = state == 1;
            p.freq = hzOf(std::clamp(static_cast<double>(unit(3 * b)), 0.0, 1.0));
            p.gainDb = std::clamp(static_cast<double>(unit(3 * b + 1)), -30.0, 30.0);
            p.q = valueOf(q, unit(3 * b + 2));
            p.shape = static_cast<of::Shape>(whole(own(b, oShape), of::kNumShapes - 1));
            p.slope = static_cast<of::Slope>(whole(own(b, oSlope), of::kNumSlopes - 1));
            p.place = static_cast<of::Placement>(whole(own(b, oPlace), 4));
            const int dynamic = whole(own(b, oDynamic), 2);
            p.dyn.on = dynamic != 0, p.dyn.spectral = dynamic == 2;
            p.dyn.rangeDb = std::clamp(static_cast<double>(own(b, oRange)), -30.0, 30.0);
            p.dyn.thresholdDb = std::clamp(static_cast<double>(own(b, oThreshold)), -90.0, 0.0);
            p.dyn.ratio = valueOf(compress, own(b, oRatio));
            p.dyn.kneeDb = std::clamp(static_cast<double>(own(b, oKnee)), 0.0, 24.0);
            p.dyn.attackMs = valueOf(attack, own(b, oAttack));
            p.dyn.releaseMs = valueOf(release, own(b, oRelease));
            p.dyn.autoThreshold = own(b, oAuto) >= 0.5f, p.dyn.below = own(b, oTrigger) >= 0.5f;
            p.dyn.external = own(b, oKey) >= 0.5f, p.dyn.resonance = own(b, oMode) >= 0.5f;
        }
        set.gainScale = std::clamp(static_cast<double>(unit(uScale)), -200.0, 200.0) / 100.0;
        set.outGainDb = std::clamp(static_cast<double>(unit(uOutput)), -36.0, 36.0);
        set.pan = std::clamp(static_cast<double>(unit(uBalance)), -1.0, 1.0);
        set.phaseMode = whole(unit(lQuality), 2);
        set.linQuality = whole(unit(lLength), 4);
        set.lookahead = whole(unit(lLookahead), 3);
        set.autoGain = whole(unit(lLevel), 2);
        set.invert = unit(lInvert) >= 0.5f, set.delta = unit(lDelta) >= 0.5f;
        engine.setSoloBand(whole(unit(lListen), bands) - 1);
        chosen = whole(unit(lBand) - 1.0f, bands - 1);
    }

    /// Whether the panel has asked for a picture in the last half second.
    bool seen() const { return now() - lookedAt < 0.5; }
    static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    /// The pictures, between two blocks, @p some bands' curves at most. True while there is more of a curve to work out.
    bool look(int some)
    {
        if (!traces) return false;
        std::uint32_t asks = 0;   // of any: the panel asks for a curve only when there is a new one, for the spectrum always
        for (int t = 0; t < cell::maxTraces; ++t) asks += traces[t].asked.load(std::memory_order_relaxed);
        if (asks != asked) asked = asks, lookedAt = now();
        if (!seen()) return false;
        const double t = now();
        std::array<float, bands> moving{};
        if (t - curveAt > 0.03) {   // what the dynamics do, some thirty times a second
            for (int b = 0; b < bands; ++b)
                if (set.bands[static_cast<std::size_t>(b)].dynamic()) lastMoving[static_cast<std::size_t>(b)] = engine.dynamicGainDb(b);
                else lastMoving[static_cast<std::size_t>(b)] = 0.0f;
            curveAt = t;
        }
        moving = lastMoving;
        if (response.follow(set.bands, moving, set.gainScale, set.phaseMode, some)) return true;
        const of::BandParams& mine = set.bands[static_cast<std::size_t>(chosen)];
        const bool other = !ownDrawn || !(mine == ownBand) || set.gainScale != ownScale || set.phaseMode != ownQuality;
        if (response.changed() || other) {
            split = 0;
            for (int b = 0; b < bands; ++b) {
                const of::BandParams& p = set.bands[static_cast<std::size_t>(b)];
                if (p.used && p.on && p.place != of::Placement::Stereo) split |= p.place >= of::Placement::Mid ? 2 : 1;
            }
            openfilter::Response::Row row;
            const auto tell = [&](int trace, of::Placement of) { response.sum(of, row), traces[trace].write(row.data(), openfilter::points); };
            tell(0, split & 1 ? of::Placement::Left : of::Placement::Stereo);
            if (split & 1) tell(1, of::Placement::Right);
            if (split & 2) tell(2, of::Placement::Mid), tell(3, of::Placement::Side);
            if (other) drawOwn(mine);
            drawn = (drawn + 1) & 0xFFFFF;
        }
        if (t - spectrumAt > 0.04) {
            const auto& row = spectrum->make(std::min(0.2, t - spectrumAt));
            traces[4].write(row.data(), static_cast<int>(row.size()));
            spectrumAt = t;
        }
        return false;
    }
    /// The band in hand alone: as it is set, and at the end of its RANGE.
    void drawOwn(const of::BandParams& mine)
    {
        ownBand = mine, ownScale = set.gainScale, ownQuality = set.phaseMode, ownDrawn = true;
        openfilter::Response::Row row{}, two{};
        if (mine.used) {
            for (int end = 0; end < 2; ++end) {
                of::BandParams p = mine;
                if (of::hasGain(p.shape)) p.gainDb = std::clamp((p.gainDb + (end && p.dyn.on ? p.dyn.rangeDb : 0.0)) * set.gainScale, -60.0, 60.0);
                p.dyn = {};
                response.draw(p, set.phaseMode, row);
                for (std::size_t i = 0; i < openfilter::points / 2; ++i)
                    two[i + static_cast<std::size_t>(end) * openfilter::points / 2] = std::fabs(row[2 * i]) > std::fabs(row[2 * i + 1]) ? row[2 * i] : row[2 * i + 1];
            }
        }
        traces[5].write(two.data(), openfilter::points);
    }

    of::Engine engine;
    of::ParamSnapshot set;
    std::array<float, valueCount> v{};
    std::array<std::array<double, cell::maxFrames>, 4> sound{};
    openfilter::Response response;
    std::unique_ptr<openfilter::Spectrum> spectrum = std::make_unique<openfilter::Spectrum>();
    std::array<float, bands> lastMoving{};
    of::BandParams ownBand;
    double ownScale = 1.0, lookedAt = -100.0, curveAt = 0.0, spectrumAt = 0.0;
    int ownQuality = 0, chosen = 0, split = 0, drawn = 0;
    bool ownDrawn = false;
    std::uint32_t asked = 0;
    float rate = 48000.0f, in = 0.0f, out = 0.0f, load = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Equalizer>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
