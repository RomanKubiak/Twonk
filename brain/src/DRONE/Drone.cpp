#include "Drone.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>

/// @file Drone.cpp
/// @brief The grain and wavetable drone, and its built-in tables (Drone.hpp).

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr int windowPoints = 1024;

/// @brief The chords' intervals, a voice each (the first voices of the chord sound).
constexpr int chords[Drone::chordCount][4] = {
    {0, 0, 0, 0},      // UNISON: the voices only detuned
    {0, 12, -12, 24},  // OCTAVES
    {0, 7, 12, 19},    // FIFTHS
    {0, 3, 7, 10},     // MINOR 7
    {0, 4, 7, 11},     // MAJOR 7
    {0, 5, 7, 12},     // SUS 4
    {0, 7, 14, 21},    // OPEN: stacked fifths
    {0, 1, 5, 6},      // CLUSTER
};

/// @brief The grains' windows, one table each.
const std::array<std::array<float, windowPoints + 1>, Drone::windowCount>& windows()
{
    static const auto tables = [] {
        std::array<std::array<float, windowPoints + 1>, Drone::windowCount> t{};
        for (int i = 0; i <= windowPoints; ++i) {
            const double x = static_cast<double>(i) / windowPoints;
            t[Drone::hann][static_cast<std::size_t>(i)] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * pi * x));
            t[Drone::triangle][static_cast<std::size_t>(i)] = static_cast<float>(1.0 - std::fabs(2.0 * x - 1.0));
            const double taper = 0.2;   // TUKEY: flat in the middle, cosine ends
            t[Drone::tukey][static_cast<std::size_t>(i)] =
                static_cast<float>(x < taper ? 0.5 - 0.5 * std::cos(pi * x / taper) : x > 1.0 - taper ? 0.5 - 0.5 * std::cos(pi * (1.0 - x) / taper) : 1.0);
            // DECAY: struck - a quick rise, then falling away (the skew moves the strike)
            t[Drone::decay][static_cast<std::size_t>(i)] =
                static_cast<float>(x < 0.5 ? std::sin(pi * x) : (std::exp(-6.0 * (x - 0.5)) - std::exp(-3.0)) / (1.0 - std::exp(-3.0)));
        }
        return t;
    }();
    return tables;
}

using cd = std::complex<double>;
void fft(std::vector<cd>& a, bool inverse)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = 2.0 * pi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        const cd wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            cd w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const cd u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if (inverse)
        for (cd& x : a) x /= static_cast<double>(n);
}

/// @brief Frames (time domain, end to end) into the wavetable's mipmaps, normalized.
void buildTable(Drone::Source& s, const std::vector<float>& frames, int frame, int count)
{
    s.frame = frame;
    s.frames = count;
    s.table.assign(static_cast<std::size_t>(count) * Drone::Source::levels * frame, 0.0f);
    std::vector<cd> spectrum(static_cast<std::size_t>(frame)), level(static_cast<std::size_t>(frame));
    for (int f = 0; f < count; ++f) {
        for (int i = 0; i < frame; ++i) spectrum[static_cast<std::size_t>(i)] = frames[static_cast<std::size_t>(f) * frame + i];
        fft(spectrum, false);
        spectrum[0] = 0.0;   // no DC
        for (int l = 0; l < Drone::Source::levels; ++l) {
            const int keep = std::max(1, (frame / 2) >> (2 * l));   // the harmonics this level holds
            for (int i = 0; i < frame; ++i) {
                const int h = i <= frame / 2 ? i : frame - i;
                level[static_cast<std::size_t>(i)] = h <= keep ? spectrum[static_cast<std::size_t>(i)] : 0.0;
            }
            fft(level, true);
            float* out = s.table.data() + (static_cast<std::size_t>(f) * Drone::Source::levels + l) * frame;
            for (int i = 0; i < frame; ++i) out[i] = static_cast<float>(level[static_cast<std::size_t>(i)].real());
        }
    }
    float peak = 1e-6f;
    for (float v : s.table) peak = std::max(peak, std::fabs(v));
    for (float& v : s.table) v *= 0.9f / peak;
}

/// @brief A frame from harmonic amplitudes (sine phase), by inverse FFT.
void additive(std::vector<float>& out, std::size_t at, int frame, const std::vector<double>& amps)
{
    std::vector<cd> spec(static_cast<std::size_t>(frame), 0.0);
    for (std::size_t n = 1; n < amps.size() && static_cast<int>(n) < frame / 2; ++n) {
        spec[n] = cd(0.0, -amps[n] * 0.5);
        spec[static_cast<std::size_t>(frame) - n] = cd(0.0, amps[n] * 0.5);
    }
    fft(spec, true);
    for (int i = 0; i < frame; ++i) out[at + static_cast<std::size_t>(i)] = static_cast<float>(spec[static_cast<std::size_t>(i)].real() * frame);
}

float midiHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

}  // namespace

const char* Drone::valueName(int v)
{
    static constexpr const char* names[valueCount] = {"POSITION", "SCAN", "SCATTER", "SIZE", "DENSITY", "JITTER", "PITCH SPREAD", "STEREO",
                                                      "REVERSE", "NOTE", "DETUNE", "TONE", "LEVEL", "ATTACK", "RELEASE", "SKEW"};
    return names[std::clamp(v, 0, valueCount - 1)];
}

namespace {
float scanSpeed(float v)   // relative to how it was recorded: -4x .. +4x, still in the middle
{
    const float s = (v - 0.5f) * 2.0f;
    if (std::fabs(s) < 0.02f) return 0.0f;
    return (s < 0.0f ? -1.0f : 1.0f) * (std::pow(65.0f, std::fabs(s)) - 1.0f) / 64.0f * 4.0f;
}
float sizeSeconds(float v) { return 0.005f * std::pow(200.0f, v); }          // 5 ms .. 1 s
float densityHz(float v) { return std::pow(300.0f, v); }                    // 1 .. 300 grains a second
float spreadSemis(float v) { return 24.0f * v * v; }                         // 0 .. 24 semitones
float noteOf(float v) { return 24.0f + 72.0f * v; }                          // C1 .. C7
float detuneCents(float v) { return 50.0f * v; }
float toneHz(float v) { return 100.0f * std::pow(200.0f, v); }               // 100 Hz .. 20 kHz
float fadeSeconds(float v) { return 0.01f * std::pow(2000.0f, v); }          // 10 ms .. 20 s
}  // namespace

std::string Drone::valueText(int which, float v)
{
    char t[32];
    switch (which) {
    case scan: std::snprintf(t, sizeof t, "%+.2fx", static_cast<double>(scanSpeed(v))); break;
    case size: std::snprintf(t, sizeof t, "%.0fms", static_cast<double>(sizeSeconds(v)) * 1000.0); break;
    case density: std::snprintf(t, sizeof t, "%.1f/s", static_cast<double>(densityHz(v))); break;
    case pitchSpread: std::snprintf(t, sizeof t, "+-%.1fst", static_cast<double>(spreadSemis(v))); break;
    case note: {
        static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const int n = static_cast<int>(std::lround(noteOf(v)));
        std::snprintf(t, sizeof t, "%s%d", names[n % 12], n / 12 - 1);
        break;
    }
    case detune: std::snprintf(t, sizeof t, "%.0fct", static_cast<double>(detuneCents(v))); break;
    case tone: if (v >= 0.995f) std::snprintf(t, sizeof t, "OPEN"); else std::snprintf(t, sizeof t, "%.0fHz", static_cast<double>(toneHz(v))); break;
    case attack:
    case release: {
        const float s = fadeSeconds(v);
        if (s < 1.0f) std::snprintf(t, sizeof t, "%.0fms", static_cast<double>(s) * 1000.0);
        else std::snprintf(t, sizeof t, "%.1fs", static_cast<double>(s));
        break;
    }
    default: std::snprintf(t, sizeof t, "%.0f%%", static_cast<double>(v) * 100.0); break;
    }
    return t;
}

const char* Drone::modeName(int m) { static constexpr const char* n[modeCount] = {"GRAIN", "WAVETABLE"}; return n[std::clamp(m, 0, modeCount - 1)]; }
const char* Drone::scanModeName(int m) { static constexpr const char* n[scanModeCount] = {"LOOP", "PING-PONG", "DRIFT", "FREEZE"}; return n[std::clamp(m, 0, scanModeCount - 1)]; }
const char* Drone::windowName(int w) { static constexpr const char* n[windowCount] = {"HANN", "TRIANGLE", "TUKEY", "DECAY"}; return n[std::clamp(w, 0, windowCount - 1)]; }
const char* Drone::quantizeName(int q) { static constexpr const char* n[quantizeCount] = {"FREE", "SEMITONES", "CHORD TONES", "OCTAVES"}; return n[std::clamp(q, 0, quantizeCount - 1)]; }
const char* Drone::chordName(int c)
{
    static constexpr const char* n[chordCount] = {"UNISON", "OCTAVES", "FIFTHS", "MINOR 7", "MAJOR 7", "SUS 4", "OPEN", "CLUSTER"};
    return n[std::clamp(c, 0, chordCount - 1)];
}
const char* Drone::builtinName(int i)
{
    static constexpr const char* n[builtinCount] = {"SAW TO SQUARE", "HARMONIC SWEEP", "PULSE WIDTH", "FORMANTS", "SINE FOLD", "RANDOM SPECTRA"};
    return n[std::clamp(i, 0, builtinCount - 1)];
}

std::shared_ptr<const Drone::Source> Drone::fromLoop(const Looper::LoopPtr& loop, int frame, float rate)
{
    auto s = std::make_shared<Source>();
    s->loop = loop;
    s->rate = rate;
    s->name = loop ? loop->name : "";
    if (!loop || loop->left.empty()) return s;
    const std::size_t len = loop->left.size();
    // the wavetable: cycles taken evenly across the whole recording, each closed on itself
    const int count = len < static_cast<std::size_t>(frame) ? 1 : static_cast<int>(std::min<std::size_t>(128, len / static_cast<std::size_t>(frame)));
    std::vector<float> frames(static_cast<std::size_t>(count) * frame);
    const auto mono = [&](double at) {
        const std::size_t i = std::min(len - 1, static_cast<std::size_t>(at));
        return 0.5f * (loop->left[i] + loop->right[i]);
    };
    for (int f = 0; f < count; ++f) {
        const double start = count > 1 ? static_cast<double>(len - static_cast<std::size_t>(frame)) * f / (count - 1) : 0.0;
        const double step = len < static_cast<std::size_t>(frame) ? static_cast<double>(len) / frame : 1.0;   // short: the whole of it, stretched
        float* out = frames.data() + static_cast<std::size_t>(f) * frame;
        for (int i = 0; i < frame; ++i) out[i] = mono(start + i * step);
        const int fade = frame / 32;   // the end blended into the start, so the cycle closes
        for (int i = 0; i < fade; ++i) {
            const float w = static_cast<float>(i) / fade;
            out[frame - fade + i] = out[frame - fade + i] * (1.0f - w) + out[i] * w;
        }
    }
    buildTable(*s, frames, frame, count);
    return s;
}

std::shared_ptr<const Drone::Source> Drone::builtin(int index, float rate)
{
    auto s = std::make_shared<Source>();
    s->rate = rate;
    s->name = builtinName(index);
    constexpr int frame = 2048, count = 64;
    std::vector<float> frames(static_cast<std::size_t>(frame) * count, 0.0f);
    std::uint32_t seed = 12345;
    const auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<double>(seed >> 8) / 16777216.0; };
    std::vector<std::vector<double>> randomSets;
    for (int k = 0; k < 6; ++k) {
        std::vector<double> a(65, 0.0);
        for (int n = 1; n <= 64; ++n) a[static_cast<std::size_t>(n)] = rnd() / std::sqrt(static_cast<double>(n));
        randomSets.push_back(a);
    }
    for (int f = 0; f < count; ++f) {
        const double k = static_cast<double>(f) / (count - 1);
        const std::size_t at = static_cast<std::size_t>(f) * frame;
        std::vector<double> amps(513, 0.0);
        switch (index) {
        case 0:   // saw, its even harmonics fading out: a square at the end
            for (int n = 1; n <= 512; ++n) amps[static_cast<std::size_t>(n)] = (n % 2 ? 1.0 : 1.0 - k) / n;
            additive(frames, at, frame, amps);
            break;
        case 1: {   // one bright band of harmonics moving up
            const double c = 1.0 + 31.0 * k;
            for (int n = 1; n <= 64; ++n) amps[static_cast<std::size_t>(n)] = std::exp(-((n - c) * (n - c)) / 4.5);
            additive(frames, at, frame, amps);
            break;
        }
        case 2: {   // a pulse narrowing
            const double w = 0.5 - 0.46 * k;
            for (int i = 0; i < frame; ++i) frames[at + static_cast<std::size_t>(i)] = (static_cast<double>(i) / frame < w ? 1.0f : -1.0f);
            break;
        }
        case 3: {   // vowels: A E I O U, two formants each, on a 110 Hz voice
            static const double f1[5] = {800, 400, 300, 450, 325}, f2[5] = {1150, 2000, 2300, 800, 700};
            const double v = k * 4.0;
            const int a = std::min(3, static_cast<int>(v));
            const double t = v - a;
            const double F1 = f1[a] + (f1[a + 1] - f1[a]) * t, F2 = f2[a] + (f2[a + 1] - f2[a]) * t;
            for (int n = 1; n <= 64; ++n) {
                const double hz = n * 110.0;
                amps[static_cast<std::size_t>(n)] = std::exp(-std::pow((hz - F1) / 90.0, 2.0)) + 0.6 * std::exp(-std::pow((hz - F2) / 130.0, 2.0)) + 0.03 / n;
            }
            additive(frames, at, frame, amps);
            break;
        }
        case 4: {   // a sine folding over on itself as it is driven
            const double g = 1.0 + 9.0 * k;
            for (int i = 0; i < frame; ++i) {
                const double v = g * std::sin(2.0 * pi * i / frame);
                const double x = 0.25 * v + 0.25;
                frames[at + static_cast<std::size_t>(i)] = static_cast<float>(4.0 * std::fabs(x - std::round(x)) - 1.0);
            }
            break;
        }
        default: {   // random spectra, one melting into the next
            const double v = k * 5.0;
            const int a = std::min(4, static_cast<int>(v));
            const double t = v - a;
            for (int n = 1; n <= 64; ++n)
                amps[static_cast<std::size_t>(n)] = randomSets[static_cast<std::size_t>(a)][static_cast<std::size_t>(n)] * (1.0 - t) +
                                                    randomSets[static_cast<std::size_t>(a + 1)][static_cast<std::size_t>(n)] * t;
            additive(frames, at, frame, amps);
            break;
        }
        }
    }
    buildTable(*s, frames, frame, count);
    // for grains: its frames end to end, as built
    s->left.resize(static_cast<std::size_t>(frame) * count);
    for (int f = 0; f < count; ++f)
        std::copy_n(s->table.data() + static_cast<std::size_t>(f) * Source::levels * frame, frame, s->left.begin() + static_cast<long>(f) * frame);
    s->right = s->left;
    return s;
}

Drone::Drone()
{
    const float defaults[valueCount] = {0.0f, 0.55f, 0.15f, 0.55f, 0.55f, 0.3f, 0.0f, 0.6f, 0.0f, 0.5f, 0.2f, 1.0f, 0.7f, 0.45f, 0.55f, 0.5f};
    for (int i = 0; i < valueCount; ++i) values[static_cast<std::size_t>(i)].store(defaults[i]);
    windows();   // built here, not on the audio thread
}

void Drone::prepare(unsigned int sampleRate)
{
    if (sampleRate > 0) rate = static_cast<float>(sampleRate);
    liveL.assign(static_cast<std::size_t>(liveSeconds * rate), 0.0f);   // the device is stopped: nothing reads it
    liveR = liveL;
    liveWrite = 0;
}

void Drone::noteEvent(int note, int velocity)
{
    for (int i = 0; i < depth; ++i)   // out of the stack first, wherever it is
        if (stack[static_cast<std::size_t>(i)] == note) {
            for (int j = i; j + 1 < depth; ++j) stack[static_cast<std::size_t>(j)] = stack[static_cast<std::size_t>(j) + 1];
            --depth;
            break;
        }
    if (velocity > 0 && depth < 16) stack[static_cast<std::size_t>(depth++)] = note;
    held.store(depth > 0 ? stack[static_cast<std::size_t>(depth - 1)] + 1 : 0, std::memory_order_release);
}

void Drone::setSource(std::shared_ptr<const Source> source)
{
    active.store(source.get(), std::memory_order_release);
    if (owned) retired.push_back({owned, -1.0});
    owned = std::move(source);
}

void Drone::collect(double now)
{
    for (auto& r : retired)
        if (r.second < 0.0) r.second = now;   // stamped the first time it is seen
    retired.erase(std::remove_if(retired.begin(), retired.end(), [now](const auto& r) { return now - r.second > 1.0; }), retired.end());
}

void Drone::setMod(int which, float depth, const float* source)
{
    if (which < 0 || which >= valueCount) return;
    modDepth[static_cast<std::size_t>(which)] = depth;
    modSource[static_cast<std::size_t>(which)] = source;
}

float Drone::random()
{
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<std::int32_t>(seed)) / 2147483648.0f;
}

int Drone::grainsShown(std::array<float, 64>& where, std::array<float, 64>& age) const
{
    const int n = grainCount.load(std::memory_order_relaxed);
    for (int i = 0; i < n; ++i) {
        where[static_cast<std::size_t>(i)] = grainWhere[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
        age[static_cast<std::size_t>(i)] = grainAge[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
    }
    return n;
}

bool Drone::render(float* left, float* right, unsigned int frames, double beat, double beatsPerFrame, bool running,
                   const float* inLeft, const float* inRight)
{
    std::fill_n(left, frames, 0.0f);
    std::fill_n(right, frames, 0.0f);
    const bool isLive = live.load(std::memory_order_relaxed) && !liveL.empty();
    // the live input into its ring, as it comes - unless FROZEN, which holds what is there
    if (isLive && inLeft && scanMode.load(std::memory_order_relaxed) != freeze) {
        std::size_t w = liveWrite.load(std::memory_order_relaxed);
        const std::size_t n = liveL.size();
        for (unsigned int f = 0; f < frames; ++f) {
            liveL[w] = inLeft[f];
            liveR[w] = inRight ? inRight[f] : inLeft[f];
            if (++w >= n) w = 0;
        }
        liveWrite.store(w, std::memory_order_relaxed);
    }
    const Source* src = active.load(std::memory_order_acquire);
    // the values this block, each moved by its modulation (its mean); POSITION is kept per sample
    std::array<float, valueCount> v;
    for (int i = 0; i < valueCount; ++i) {
        float x = values[static_cast<std::size_t>(i)].load(std::memory_order_relaxed);
        if (modSource[static_cast<std::size_t>(i)] && i != position && frames > 0) {
            float sum = 0.0f;
            for (unsigned int f = 0; f < frames; ++f) sum += modSource[static_cast<std::size_t>(i)][f];
            x += modDepth[static_cast<std::size_t>(i)] * sum / static_cast<float>(frames);
        }
        v[static_cast<std::size_t>(i)] = std::clamp(x, 0.0f, 1.0f);
    }
    const float* posMod = modSource[position];
    const float posDepth = modDepth[position];
    modSource.fill(nullptr);

    // KEYS: a held note opens it and is its pitch; ON holds it open regardless
    const int note0 = held.load(std::memory_order_acquire) - 1;
    const bool keyed = keys.load(std::memory_order_relaxed);
    if (keyed && note0 >= 0) played = static_cast<float>(note0);
    const bool hasSource = isLive || (src && src->length() > 0);
    const bool gate = hasSource && (on.load(std::memory_order_relaxed) || (keyed && note0 >= 0));
    bool anyGrain = false;
    for (const Grain& g : pool) anyGrain = anyGrain || g.live;
    if (!gate && env < 1e-5f && !anyGrain) {
        env = 0.0f;
        envShown.store(0.0f, std::memory_order_relaxed);
        grainCount.store(0, std::memory_order_relaxed);
        return false;
    }
    const int m = isLive ? grain : mode.load(std::memory_order_relaxed);   // the live input is for grains
    if (!src && !isLive) return false;
    const std::size_t len = isLive ? liveL.size() : m == wavetable ? static_cast<std::size_t>(src->frames) : src->length();
    if (len == 0) return false;

    // --- the scan: where in the source it has got to, this block
    const double lengthSeconds = isLive ? liveSeconds : m == wavetable ? 4.0 : static_cast<double>(src->length()) / src->rate;   // a table "lasts" 4 s at 1x
    const double blockSeconds = static_cast<double>(frames) / rate;
    const float speed = scanSpeed(v[scan]);
    const int sm = scanMode.load(std::memory_order_relaxed);
    if (sync.load(std::memory_order_relaxed) && sm != freeze) {   // across the whole source in a note value of the transport
        static constexpr double beatsOf[] = {32.0, 16.0, 8.0, 4.0, 2.0, 1.0};
        const double span = beatsOf[std::clamp(division.load(std::memory_order_relaxed), 0, 5)];
        const double f = std::fmod(beat / span, 1.0);
        scanOffset = v[scan] < 0.5f ? -f : f;
        if (sm == pingPong) scanOffset = f < 0.5 ? 2.0 * f : 2.0 - 2.0 * f;
        (void)running, (void)beatsPerFrame;
    } else if (sm == loopScan || sm == pingPong) {
        scanOffset += speed * blockSeconds / lengthSeconds;
    } else if (sm == drift) {   // a random walk, SCAN setting how far it wanders
        driftVelocity = 0.98 * driftVelocity + 0.02 * random() * (0.05 + std::fabs(speed));
        scanOffset += driftVelocity * blockSeconds / lengthSeconds;
    }
    scanOffset -= std::floor(scanOffset * 0.5) * 2.0;   // kept in 0..2 for the ping-pong
    const auto place = [&](double p) {   // a position into 0..1, wrapped or reflected
        if (sm == pingPong) {
            p = std::fmod(p, 2.0);
            if (p < 0.0) p += 2.0;
            return p > 1.0 ? 2.0 - p : p;
        }
        return p - std::floor(p);
    };
    const double scanPos = place(v[position] + scanOffset);
    scanAt.store(static_cast<float>(scanPos), std::memory_order_relaxed);

    // --- the chord
    const int n = std::clamp(voices.load(std::memory_order_relaxed), 1, 4);
    const int c = std::clamp(chord.load(std::memory_order_relaxed), 0, chordCount - 1);
    const float baseNote = keyed && played >= 0.0f ? played : noteOf(v[note]);   // KEYS: the note played
    const auto detuneOf = [&](int k) { return n > 1 ? (static_cast<float>(k) / static_cast<float>(n - 1) - 0.5f) * 2.0f * detuneCents(v[detune]) / 100.0f : 0.0f; };

    // --- the gate's fade and the tone
    const float fadeCoef = 1.0f - std::exp(-1.0f / (fadeSeconds(gate ? v[attack] : v[release]) * rate));
    const float target = gate ? 1.0f : 0.0f;
    const float toneCoef = v[tone] >= 0.995f ? 1.0f : 1.0f - std::exp(-2.0f * static_cast<float>(pi) * toneHz(v[tone]) / rate);
    const float lvl = v[level] * v[level] * 1.5f;

    if (m == grain) {
        const float* sl = isLive ? liveL.data() : src->l();
        const float* sr = isLive ? liveR.data() : src->r();
        const double srcLen = static_cast<double>(len);
        const float srcRate = isLive ? rate : src->rate;
        // the live ring: positions count from where it is writing (0: the oldest, 1: just now)
        const double origin = isLive ? static_cast<double>(liveWrite.load(std::memory_order_relaxed)) : 0.0;
        const float dens = densityHz(v[density]);
        const double interval = rate / dens;
        const float sizeSec = sizeSeconds(v[size]);
        // the gain from how many grains overlap: no pumping as they come and go
        const float overlap = std::max(1.0f, dens * sizeSec);
        gainSmooth += 0.1f * (1.0f / std::sqrt(overlap) - gainSmooth);
        const auto& win = windows()[static_cast<std::size_t>(std::clamp(window.load(std::memory_order_relaxed), 0, windowCount - 1))];
        const float sk = 0.05f + 0.9f * v[skew];
        const float rise = 0.5f / sk, fall = 0.5f / (1.0f - sk);   // SKEW's two slopes, divided once
        const int q = quantize.load(std::memory_order_relaxed);
        // 4-point Hermite at the four samples around a grain's place (indices already wrapped)
        const auto hermite = [](const float* d, std::size_t i0, std::size_t i1, std::size_t i2, std::size_t i3, float x) {
            const float y0 = d[i0], y1 = d[i1], y2 = d[i2], y3 = d[i3];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * x + c2) * x + c1) * x + y1;
        };
        for (unsigned int f = 0; f < frames; ++f) {
            // a new grain when its time comes (keeping the fraction), if there is room for one
            countdown -= 1.0;
            while (countdown <= 0.0) {
                countdown += std::max(1.0, interval * (1.0 + v[jitter] * random()));
                if (!gate) continue;
                Grain* g = nullptr;
                for (Grain& x : pool)
                    if (!x.live) { g = &x; break; }
                if (!g) continue;   // full: drop the new one, the sounding ones keep their windows
                const int k = voiceTurn++ % n;
                float spread = spreadSemis(v[pitchSpread]) * random();
                if (q == semitones) spread = std::round(spread);
                else if (q == octaves) spread = std::round(spread / 12.0f) * 12.0f;
                else if (q == chordTones) {   // to the nearest of the chord's notes, in any octave
                    float best = 0.0f, dist = 1e9f;
                    for (int oct = -2; oct <= 2; ++oct)
                        for (int i = 0; i < 4; ++i) {
                            const float cand = static_cast<float>(chords[c][i] % 12 + 12 * oct);
                            if (std::fabs(cand - spread) < dist) dist = std::fabs(cand - spread), best = cand;
                        }
                    spread = best;
                }
                const float semis = baseNote - 60.0f + static_cast<float>(chords[c][k]) + detuneOf(k) + spread;
                double step = std::pow(2.0, semis / 12.0) * srcRate / rate;
                if (0.5f + 0.5f * random() < v[reverse]) step = -step;
                g->live = true;
                g->pos = place(scanPos + 0.5 * v[scatter] * v[scatter] * random()) * srcLen + origin;
                if (g->pos >= srcLen) g->pos -= srcLen;   // kept inside the source from here on
                g->step = step;
                g->age = 0;
                g->length = std::max(16, static_cast<int>(sizeSec * rate * (1.0f + 0.3f * v[jitter] * random())));
                g->invLength = 1.0f / static_cast<float>(g->length);
                const float pan = v[stereo] * random();   // equal power across the field
                g->gainL = std::cos((pan + 1.0f) * static_cast<float>(pi) * 0.25f);
                g->gainR = std::sin((pan + 1.0f) * static_cast<float>(pi) * 0.25f);
            }
            float outL = 0.0f, outR = 0.0f;
            for (Grain& g : pool) {
                if (!g.live) continue;
                float x = static_cast<float>(g.age) * g.invLength;
                x = x < sk ? x * rise : 0.5f + (x - sk) * fall;   // SKEW: where the window peaks
                const float wi = x * windowPoints;
                const int i0 = std::min(windowPoints - 1, static_cast<int>(wi));
                const float w = win[static_cast<std::size_t>(i0)] + (win[static_cast<std::size_t>(i0) + 1] - win[static_cast<std::size_t>(i0)]) * (wi - static_cast<float>(i0));
                // its place, kept in 0..len as it moves: the neighbours by compare, not fmod
                const std::size_t s1 = std::min(static_cast<std::size_t>(g.pos), len - 1);
                const std::size_t s0 = s1 == 0 ? len - 1 : s1 - 1;
                const std::size_t s2 = s1 + 1 == len ? 0 : s1 + 1;
                const std::size_t s3 = s2 + 1 == len ? 0 : s2 + 1;
                const float t = static_cast<float>(g.pos - static_cast<double>(s1));
                outL += hermite(sl, s0, s1, s2, s3, t) * w * g.gainL;
                outR += hermite(sr, s0, s1, s2, s3, t) * w * g.gainR;
                g.pos += g.step;
                if (g.pos >= srcLen) g.pos -= srcLen;
                else if (g.pos < 0.0) g.pos += srcLen;
                if (++g.age >= g.length) g.live = false;
            }
            env += (target - env) * fadeCoef;
            toneL += (outL * gainSmooth - toneL) * toneCoef;
            toneR += (outR * gainSmooth - toneR) * toneCoef;
            left[f] = toneL * lvl * env;
            right[f] = toneR * lvl * env;
        }
        // the grains, for the screen
        int shown = 0;
        for (const Grain& g : pool)
            if (g.live && shown < 64) {
                double at = (g.pos - origin) / srcLen;
                at -= std::floor(at);
                grainWhere[static_cast<std::size_t>(shown)].store(static_cast<float>(at), std::memory_order_relaxed);
                grainAge[static_cast<std::size_t>(shown)].store(static_cast<float>(g.age) / static_cast<float>(g.length), std::memory_order_relaxed);
                ++shown;
            }
        grainCount.store(shown, std::memory_order_relaxed);
    } else {
        // --- the wavetable: an oscillator per voice, the scan through the frames sample by sample
        const int frameLen = src->frame, frameCount = src->frames;
        grainCount.store(0, std::memory_order_relaxed);
        if (frameCount <= 0 || src->table.empty()) return false;
        std::array<double, 4> inc{};
        std::array<int, 4> lvlIndex{};
        std::array<float, 4> panL{}, panR{};
        for (int k = 0; k < n; ++k) {
            const float hz = midiHz(baseNote + static_cast<float>(chords[c][k]) + detuneOf(k));
            inc[static_cast<std::size_t>(k)] = static_cast<double>(hz) / rate;
            const float maxHarm = 0.45f * rate / hz;   // the mipmap that keeps under Nyquist
            int l = 0;
            while (l < Source::levels - 1 && static_cast<float>((frameLen / 2) >> (2 * l)) > maxHarm) ++l;
            lvlIndex[static_cast<std::size_t>(k)] = l;
            const float pan = n > 1 ? (static_cast<float>(k) / static_cast<float>(n - 1) * 2.0f - 1.0f) * v[stereo] : 0.0f;
            panL[static_cast<std::size_t>(k)] = std::cos((pan + 1.0f) * static_cast<float>(pi) * 0.25f);
            panR[static_cast<std::size_t>(k)] = std::sin((pan + 1.0f) * static_cast<float>(pi) * 0.25f);
        }
        const float norm = 1.0f / std::sqrt(static_cast<float>(n));
        for (unsigned int f = 0; f < frames; ++f) {
            const double p = place(std::clamp(v[position] + (posMod ? posDepth * posMod[f] : 0.0f), 0.0f, 1.0f) + scanOffset);
            float outL = 0.0f, outR = 0.0f;
            for (int k = 0; k < n; ++k) {
                // SCATTER spreads the voices across the frames
                const double spreadFrames = n > 1 ? (static_cast<double>(k) / (n - 1) - 0.5) * v[scatter] * frameCount : 0.0;
                const double fi = std::clamp(p * (frameCount - 1) + spreadFrames, 0.0, static_cast<double>(frameCount - 1));
                const int f0 = static_cast<int>(fi), f1 = std::min(f0 + 1, frameCount - 1);
                const float ft = static_cast<float>(fi - f0);
                double& ph = phase[static_cast<std::size_t>(k)];
                const double si = ph * frameLen;
                const int i0 = static_cast<int>(si) % frameLen, i1 = (i0 + 1) % frameLen;
                const float st = static_cast<float>(si - std::floor(si));
                const int l = lvlIndex[static_cast<std::size_t>(k)];
                const float* a = src->table.data() + (static_cast<std::size_t>(f0) * Source::levels + l) * frameLen;
                const float* b = src->table.data() + (static_cast<std::size_t>(f1) * Source::levels + l) * frameLen;
                const float sa = a[i0] + (a[i1] - a[i0]) * st, sb = b[i0] + (b[i1] - b[i0]) * st;
                const float s = sa + (sb - sa) * ft;
                outL += s * panL[static_cast<std::size_t>(k)];
                outR += s * panR[static_cast<std::size_t>(k)];
                ph += inc[static_cast<std::size_t>(k)];
                if (ph >= 1.0) ph -= 1.0;
            }
            env += (target - env) * fadeCoef;
            toneL += (outL * norm - toneL) * toneCoef;
            toneR += (outR * norm - toneR) * toneCoef;
            left[f] = toneL * lvl * env;
            right[f] = toneR * lvl * env;
        }
    }
    envShown.store(env, std::memory_order_relaxed);
    return true;
}
