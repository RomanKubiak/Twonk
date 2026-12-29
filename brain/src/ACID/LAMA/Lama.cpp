#include "Lama.hpp"

#include <cmath>
#include <cstdio>
#include <string>

/// @file Lama.cpp
/// @brief The ACID LAMA's controls, presets, voice and effects (Lama.hpp).

using soviet::blep;
using soviet::softTanh;

namespace {
constexpr float pi = 3.14159265f, tau = 6.28318531f;
constexpr int chunk = 16;            // the pitch, the vowel and the notes are looked at this often
constexpr float unevenness = 1.285f; // the right echo's time by the left's, as the original's 398 ms by 310

const Lama::Spec panelSpecs[Lama::sqKnobs] = {
    {"vowel", "VOWEL", 0, 0.5f}, {"head", "HEAD SIZE", 0, 0.5f}, {"breath", "BREATH", 0, 0.25f}, {"throat", "THROAT", 0, 0.55f},
    {"glide", "GLIDE", 0, 0.35f}, {"vibdepth", "VIBRATO", 0, 0.15f}, {"vibrate", "VIB RATE", 0, 0.5f}, {"octave", "OCTAVE", 5, 2.0f},
    {"singer", "SINGER", Lama::people, 0.0f}, {"says", "SAYS", static_cast<int>(lama::Say::count), 0.0f},
    {"chant", "CHANT", 0, 0.0f}, {"chantrate", "CHANT RATE", 0, 0.5f}, {"chantsync", "CHANT CLOCK", 2, 1.0f}, {"chantshape", "CHANT SHAPE", 4, 0.0f},
    {"choir", "CHOIR", 6, 0.0f}, {"detune", "DETUNE", 0, 0.3f}, {"spread", "SPREAD", 0, 0.7f},
    {"attack", "ATTACK", 0, 0.15f}, {"decay", "DECAY", 0, 0.6f}, {"sustain", "SUSTAIN", 0, 1.0f}, {"release", "RELEASE", 0, 0.45f},
    {"wave", "WAVE", 0, 0.0f}, {"waveshape", "WAVE SHAPE", 2, 0.0f}, {"cutoff", "CUTOFF", 0, 1.0f}, {"reso", "RESONANCE", 0, 0.0f},
    {"envamt", "ENV MOD", 0, 0.0f}, {"envdecay", "ENV DECAY", 0, 0.45f}, {"drive", "DRIVE", 0, 0.0f},
    {"chorus", "CHORUS", 0, 0.0f}, {"glitch", "GLITCH", 0, 0.0f}, {"glitchrate", "GLITCH RATE", 4, 1.0f}, {"glitchhold", "FREEZE", 2, 0.0f},
    {"echo", "ECHO", 0, 0.5f}, {"echotime", "ECHO TIME", 0, 0.667f}, {"echosync", "ECHO CLOCK", 2, 0.0f}, {"echoback", "FEEDBACK", 0, 0.5f},
    {"bendto", "WHEEL TO", 2, 0.0f}, {"padscale", "PAD SCALE", 6, 0.0f}, {"padspan", "PAD SPAN", 3, 0.0f}, {"volume", "VOLUME", 0, 0.7f},
    {"padon", "PAD", 2, 0.0f}, {"padx", "PAD PITCH", 0, 0.5f},
};

// OOH, OH, AH, EH, EE: the formants of a man's voice, their levels in dB, and how wide each is
constexpr int vowels = 5;
constexpr float vowelHz[vowels][Lama::formants] = {
    {300, 620, 2300, 3200, 3900}, {430, 820, 2700, 3100, 3900}, {740, 1150, 2800, 3400, 4200}, {480, 1850, 2600, 3400, 4300}, {280, 2200, 2950, 3600, 4500}};
constexpr float vowelDb[vowels][Lama::formants] = {
    {0, -9, -22, -26, -34}, {0, -6, -18, -22, -32}, {0, -3, -12, -15, -26}, {0, -5, -7, -12, -22}, {0, -7, -7, -10, -20}};
constexpr float widthHz[Lama::formants] = {40, 55, 75, 100, 130};

constexpr double divisions[] = {4, 3, 2, 1.5, 4.0 / 3, 1, 0.75, 2.0 / 3, 0.5, 0.375, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
constexpr const char* divisionNames[] = {"1/1", "1/2D", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32"};
constexpr int divisionCount = static_cast<int>(std::size(divisions));
int divisionOf(float k) { return std::clamp(static_cast<int>(k * static_cast<float>(divisionCount - 1) + 0.5f), 0, divisionCount - 1); }
constexpr double glitchBeats[4] = {1.0, 0.5, 0.25, 0.125};

/// What the sequencer's pages can go to past OFF and PITCH: the sound's knobs.
const std::vector<int>& destKnobs()
{
    static const std::vector<int> list = [] {
        std::vector<int> v;
        for (int c = 0; c <= Lama::volume; ++c)
            if (panelSpecs[c].positions == 0) v.push_back(c);
        return v;
    }();
    return list;
}
float at(const float (&table)[vowels][Lama::formants], float v, int f)
{
    const float p = std::clamp(v, 0.0f, 1.0f) * static_cast<float>(vowels - 1);
    const int i = std::min(static_cast<int>(p), vowels - 2);
    const float x = p - static_cast<float>(i);
    return table[i][f] + (table[i + 1][f] - table[i][f]) * x;
}
}  // namespace

double Lama::beatsOf(float k) { return divisions[divisionOf(k)]; }
const char* Lama::divisionName(float k) { return divisionNames[divisionOf(k)]; }

std::array<float, Lama::formants> Lama::formantsAt(float v)
{
    std::array<float, formants> f{};
    for (int k = 0; k < formants; ++k) f[static_cast<std::size_t>(k)] = at(vowelHz, v, k);
    return f;
}

int Lama::sqDestCount() { return 2 + static_cast<int>(destKnobs().size()); }
int Lama::sqDestControl(int d)
{
    if (d <= 0) return -1;
    if (d == 1) return -2;
    const std::size_t k = static_cast<std::size_t>(d - 2);
    return k < destKnobs().size() ? destKnobs()[k] : -1;
}

const Lama::Spec& Lama::spec(int c)
{
    struct Table {
        std::array<Spec, controlCount> specs{};
        std::array<std::string, controlCount> keys, names;
        Table()
        {
            for (int k = 0; k < sqKnobs; ++k) specs[static_cast<std::size_t>(k)] = panelSpecs[k];
            const auto place = [](int control) { return static_cast<float>(std::find(destKnobs().begin(), destKnobs().end(), control) - destKnobs().begin() + 2); };
            const float destDef[StepSeq::pages] = {1.0f, place(vowel), place(cutoff)};
            const float amountDef[StepSeq::pages] = {1.0f, 1.0f, 0.25f};   // the vowel up from the knob's, the filter down from it
            for (int o = 0; o < StepSeq::count; ++o) {
                const std::size_t i = static_cast<std::size_t>(sqKnobs + o);
                int positions = 0;
                float def = 0.0f;
                StepSeq::describe(o, keys[i], names[i], positions, def, sqDestCount(), destDef, amountDef);
                specs[i] = {keys[i].c_str(), names[i].c_str(), positions, def};
            }
        }
    };
    static const Table table;
    return table.specs[static_cast<std::size_t>(std::clamp(c, 0, controlCount - 1))];
}

const char* Lama::positionName(int c, int p)
{
    if (c >= sqDest && c < sqDest + StepSeq::pages) {
        const int d = sqDestControl(p);
        return d == -1 ? "OFF" : d == -2 ? "PITCH" : spec(d).name;
    }
    if (c >= sqKnobs) return StepSeq::positionName(c - sqKnobs, p);
    static constexpr const char* octaves[5] = {"-2", "-1", "0", "+1", "+2"};
    static constexpr const char* shapes[4] = {"SINE", "SAW", "STEPS", "DICE"};
    static constexpr const char* scales[6] = {"FREE", "SEMITONES", "MINOR", "PHRYGIAN", "PENTATONIC", "HIRAJOSHI"};
    static constexpr const char* rates[4] = {"1/4", "1/8", "1/16", "1/32"};
    static constexpr const char* counts[6] = {"1", "2", "3", "4", "5", "6"};
    static constexpr const char* spans[3] = {"1 OCT", "2 OCT", "3 OCT"};
    static constexpr const char* names[people] = {"MONK", "SOPRANO", "ALTO", "TENOR", "BASS", "GROWLER", "SCREAMER"};
    static constexpr const char* syllables[static_cast<int>(lama::Say::count)] = {"VOWEL", "LA", "BA", "MA"};
    const int n = std::clamp(p, 0, std::max(0, spec(c).positions - 1));
    switch (c) {
    case octave: return octaves[n];
    case singer: return names[n];
    case says: return syllables[n];
    case chantShape: return shapes[n];
    case padScale: return scales[n];
    case glitchRate: return rates[n];
    case choir: return counts[n];
    case padSpan: return spans[n];
    case waveShape: return n ? "SQUARE" : "SAW";
    case bendTo: return n ? "PITCH" : "VOWEL";
    case chantSync:
    case echoSync: return n ? "TEMPO" : "FREE";
    default: return n ? "ON" : "OFF";
    }
}

std::string Lama::valueText(int c, float v)
{
    char t[24];
    const auto time = [&t](float s) {
        if (s < 1.0f) std::snprintf(t, sizeof t, "%.0f MS", static_cast<double>(s * 1000.0f));
        else std::snprintf(t, sizeof t, "%.1f S", static_cast<double>(s));
        return std::string(t);
    };
    const auto hz = [&t](float f) {
        if (f < 10.0f) std::snprintf(t, sizeof t, "%.1f HZ", static_cast<double>(f));
        else if (f < 1000.0f) std::snprintf(t, sizeof t, "%.0f HZ", static_cast<double>(f));
        else std::snprintf(t, sizeof t, "%.1f KHZ", static_cast<double>(f / 1000.0f));
        return std::string(t);
    };
    switch (c) {
    case vowel: {
        static constexpr const char* names[vowels] = {"OOH", "OH", "AH", "EH", "EE"};
        return names[std::clamp(static_cast<int>(v * 4.0f + 0.5f), 0, vowels - 1)];
    }
    case head: std::snprintf(t, sizeof t, "%+.0f", static_cast<double>((v - 0.5f) * 200.0f)); return t;
    case glide: return glideSeconds(v) <= 0.0f ? "OFF" : time(glideSeconds(v)) + "/OCT";
    case vibRate: return hz(1.5f * std::pow(6.0f, v));
    case detune: std::snprintf(t, sizeof t, "%.0f CENT", static_cast<double>(v * 40.0f)); return t;
    case attack:
    case decay:
    case release: return time(timeSeconds(v));
    case cutoff: return hz(cutoffHz(v));
    case envDecay: return time(envSeconds(v));
    default: std::snprintf(t, sizeof t, "%.0f%%", static_cast<double>(v * 100.0f)); return t;
    }
}

const std::vector<Lama::Preset>& Lama::presets()
{
    // the first five in the spirit of the original's five singers; then the party
    static const std::vector<Preset> list = {
        {"MOUNTAIN MORNING", {}},
        {"LITTLE BROTHER", {{head, 0.85f}, {glide, 0.25f}, {echo, 0.3f}, {vibDepth, 0.25f}, {octave, 3}}},
        {"DEEP HALL", {{head, 0.18f}, {glide, 0.6f}, {echo, 0.7f}, {echoBack, 0.65f}, {octave, 1}, {breath, 0.35f}, {release, 0.6f}}},
        {"DRY AS DUST", {{echo, 0.0f}, {head, 0.62f}, {breath, 0.1f}, {throat, 0.8f}}},
        {"THE GREAT SLIDE", {{glide, 1.0f}, {echo, 0.8f}, {echoBack, 0.72f}, {head, 0.7f}, {vibDepth, 0.35f}, {release, 0.65f}}},
        {"MIDNIGHT CHOIR", {{choir, 5}, {detune, 0.45f}, {spread, 1.0f}, {chorus, 0.5f}, {attack, 0.55f}, {release, 0.75f}, {echo, 0.5f}, {throat, 0.35f}}},
        {"SQUELCH SUTRA", {{glide, 0.12f}, {cutoff, 0.38f}, {reso, 0.8f}, {envAmt, 0.55f}, {envDecay, 0.4f}, {drive, 0.45f}, {wave, 0.45f}, {echo, 0.35f}, {echoSync, 1}, {echoTime, 0.69f}, {throat, 0.85f}, {octave, 1}}},
        {"NEON NIRVANA", {{choir, 3}, {detune, 0.35f}, {wave, 0.35f}, {chorus, 0.8f}, {cutoff, 0.78f}, {reso, 0.2f}, {envAmt, 0.15f}, {echo, 0.55f}, {echoSync, 1}, {echoTime, 0.46f}, {release, 0.6f}}},
        {"OM MACHINE", {{chantDepth, 0.9f}, {chantRate, 0.62f}, {chantShape, 1}, {vowel, 0.35f}, {wave, 0.3f}, {octave, 1}, {echo, 0.4f}, {echoSync, 1}, {echoTime, 0.46f}, {drive, 0.3f}}},
        {"VOWEL ROBOT", {{chantDepth, 1.0f}, {chantRate, 0.85f}, {chantShape, 3}, {vibDepth, 0.0f}, {breath, 0.0f}, {throat, 1.0f}, {glide, 0.0f}, {drive, 0.6f}, {echo, 0.2f}, {release, 0.2f}}},
        {"BROKEN PRAYER TAPE", {{glitch, 0.6f}, {glitchRate, 2}, {chorus, 0.35f}, {drive, 0.35f}, {cutoff, 0.72f}, {echo, 0.5f}, {echoSync, 1}, {echoTime, 0.46f}}},
        {"ACID ENLIGHTENMENT", {{chantDepth, 0.7f}, {chantRate, 0.85f}, {chantShape, 2}, {cutoff, 0.42f}, {reso, 0.75f}, {envAmt, 0.45f}, {drive, 0.55f}, {glitch, 0.35f}, {glitchRate, 2}, {echo, 0.45f}, {echoSync, 1}, {echoTime, 0.46f}, {choir, 2}, {detune, 0.25f}}},
        {"GIANT IN THE FOG", {{head, 0.0f}, {octave, 0}, {throat, 0.3f}, {breath, 0.6f}, {wave, 0.25f}, {attack, 0.6f}, {release, 0.8f}, {glide, 0.8f}, {echo, 0.7f}, {echoBack, 0.75f}, {chorus, 0.4f}}},
        {"HELIUM NOVICES", {{head, 1.0f}, {octave, 3}, {choir, 3}, {detune, 0.6f}, {vibDepth, 0.4f}, {vibRate, 0.8f}, {glide, 0.2f}, {echo, 0.35f}}},
        // the recorded singers
        {"DIVA IN CHROME", {{singer, soprano}, {octave, 3}, {glide, 0.2f}, {vibDepth, 0.5f}, {vibRate, 0.72f}, {attack, 0.35f}, {release, 0.6f}, {echo, 0.45f}}},
        {"GLASS CHOIR", {{singer, soprano}, {octave, 3}, {vowel, 0.1f}, {choir, 5}, {detune, 0.4f}, {spread, 1.0f}, {chorus, 0.35f}, {attack, 0.6f}, {release, 0.78f}, {vibDepth, 0.3f}, {glide, 0.0f}, {echo, 0.45f}}},
        {"LA LA LAND", {{singer, alto}, {says, 1}, {choir, 3}, {detune, 0.35f}, {spread, 0.9f}, {glide, 0.0f}, {release, 0.45f}, {vibDepth, 0.25f}, {echo, 0.35f}, {echoSync, 1}, {echoTime, 0.46f}}},
        {"BLACK SHEEP", {{singer, tenor}, {says, 2}, {vowel, 0.6f}, {glide, 0.0f}, {vibDepth, 0.35f}, {vibRate, 0.85f}, {release, 0.35f}, {echo, 0.25f}}},
        {"TENOR ON THE FLOOR", {{singer, tenor}, {glide, 0.15f}, {cutoff, 0.5f}, {reso, 0.65f}, {envAmt, 0.5f}, {drive, 0.35f}, {wave, 0.3f}, {echo, 0.4f}, {echoSync, 1}, {echoTime, 0.46f}, {throat, 0.75f}}},
        {"CRYPT OF BASSES", {{singer, bass}, {octave, 1}, {vowel, 0.25f}, {choir, 5}, {detune, 0.35f}, {spread, 1.0f}, {attack, 0.55f}, {release, 0.75f}, {glide, 0.1f}, {echo, 0.55f}, {echoBack, 0.6f}}},
        {"HUMMING CONVENT", {{singer, alto}, {says, 3}, {vowel, 0.35f}, {choir, 5}, {detune, 0.3f}, {spread, 1.0f}, {breath, 0.5f}, {throat, 0.35f}, {attack, 0.4f}, {release, 0.7f}, {chorus, 0.3f}}},
        {"BASEMENT GROWL", {{singer, growler}, {glide, 0.0f}, {drive, 0.25f}, {release, 0.35f}, {echo, 0.15f}}},
        {"LEGION", {{singer, growler}, {choir, 5}, {detune, 0.9f}, {spread, 1.0f}, {octave, 1}, {drive, 0.35f}, {attack, 0.3f}, {release, 0.6f}, {vowel, 0.35f}, {echo, 0.4f}, {echoBack, 0.6f}}},
        {"BURNING SCREAM", {{singer, screamer}, {glide, 0.0f}, {release, 0.45f}, {drive, 0.2f}, {echo, 0.35f}, {echoSync, 1}, {echoTime, 0.46f}}},
        {"SCREAM CHOPPER", {{singer, screamer}, {glitch, 0.7f}, {glitchRate, 2}, {chantDepth, 0.8f}, {chantRate, 0.85f}, {chantShape, 2}, {drive, 0.4f}, {echo, 0.3f}, {echoSync, 1}, {echoTime, 0.46f}}},
    };
    return list;
}

Lama::Lama()
{
    for (int c = 0; c < controlCount; ++c) controls[static_cast<std::size_t>(c)].store(spec(c).def);
    for (std::size_t s = 0; s < choirs.size(); ++s) choirs[s].seed = 0x9E37u * (static_cast<std::uint32_t>(s) * 2u + 1u);
}

float Lama::dice(std::uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

void Lama::prepare(unsigned int sampleRate)
{
    rate = static_cast<float>(sampleRate ? sampleRate : 48000);
    for (Singer& s : choirs) s.ring.fill(0.0f);
    chorL.assign(static_cast<std::size_t>(rate * 0.03f) + 4, 0.0f);
    chorR = chorL;
    echoL.assign(static_cast<std::size_t>(rate * 6.0f), 0.0f);
    echoR = echoL;
    tapeL.assign(static_cast<std::size_t>(rate * 4.0f), 0.0f);
    tapeR = tapeL;
    throatOf.prepare(rate);
    hopAt = lama::Throat::hop;
    chorAt = echoAt = tapeAt = ringAt = 0;
    tapL = tapR = 0.0f;
    ladderL = ladderR = {};
    stage = idle;
    env = acid = level = 0.0f;
    quiet = 1e9f;
}

float Lama::padNote(float x) const
{
    const float low = 48.0f, span = 12.0f * static_cast<float>(static_cast<int>(get(padSpan) + 0.5f) + 1);
    const float n = std::clamp(x, 0.0f, 1.0f) * span;
    static constexpr std::uint16_t sets[6] = {0, 0xFFF, 0b010110101101, 0b010110101011, 0b010010101001, 0b000110001101};
    const std::uint16_t set = sets[std::clamp(static_cast<int>(get(padScale) + 0.5f), 0, 5)];
    if (!set) return low + n;
    float best = 0.0f, off = 1e9f;
    for (int k = 0; k <= static_cast<int>(span); ++k)
        if (set >> (k % 12) & 1)
            if (const float d = std::fabs(static_cast<float>(k) - n); d < off) off = d, best = static_cast<float>(k);
    return low + best;
}

/// One cycle's grain into the singer's ring: the formants, and a little noise that starts another way each time.
void Lama::grain(Singer& s, unsigned from, float late, float hz, float size, float breathNow, float throatNow)
{
    constexpr int lanes = 8;   // five formants, three of breath
    alignas(16) float re[lanes], im[lanes], cr[lanes], ci[lanes];
    const float loud = 0.30f * std::sqrt(130.0f / std::clamp(hz, 40.0f, 1200.0f));
    const float tilt = (throatNow - 0.55f) * 22.0f;   // a tense throat: its high formants up, a loose one's down
    for (int k = 0; k < lanes; ++k) {
        float f, amp, width, phase = 0.0f;
        if (k < formants) {
            const std::size_t i = static_cast<std::size_t>(k);
            f = hzOf[i] * size;
            const float closed = shut > 0.0f ? shut * shutDb(say, hzOf[i]) : 0.0f;
            amp = std::pow(10.0f, (closed + at(vowelDb, vowelNow, k) + (k > 0 ? tilt * (0.5f + 0.17f * static_cast<float>(k)) : 0.0f)) * 0.05f);
            width = widthHz[k];
        } else {
            f = (2400.0f + 5200.0f * dice(s.seed)) * std::sqrt(size);
            amp = breathNow * breathNow * 0.9f * dice(s.seed);
            width = 160.0f;
            phase = tau * dice(s.seed);
        }
        f = std::min(f, rate * 0.45f);
        if (f > rate * 0.4f) amp = 0.0f;
        const float w = tau * f / rate, d = std::exp(-pi * width / rate);
        const float a = loud * amp * std::exp(-pi * width / rate * late);
        re[k] = a * std::cos(phase + w * late);
        im[k] = a * std::sin(phase + w * late);
        cr[k] = d * std::cos(w);
        ci[k] = d * std::sin(w);
    }
    // it comes up in a moment - the softer the throat, the longer - and is let down before it has died away
    const int rise = std::max(8, static_cast<int>(rate * (0.0032f - 0.0026f * throatNow)));
    const int hold = static_cast<int>(rate * 0.014f), length = std::min(static_cast<int>(rate * 0.021f), ringSize - 64);
    const float upStep = pi / static_cast<float>(rise), downStep = pi / static_cast<float>(length - hold);
    for (int n = 0; n < length; ++n) {
        float y = 0.0f;
        for (int k = 0; k < lanes; ++k) y += im[k];
        for (int k = 0; k < lanes; ++k) {
            const float r = re[k] * cr[k] - im[k] * ci[k];
            im[k] = re[k] * ci[k] + im[k] * cr[k];
            re[k] = r;
        }
        if (n < rise) y *= 0.5f - 0.5f * std::cos((static_cast<float>(n) + late) * upStep);
        else if (n > hold) y *= 0.5f + 0.5f * std::cos(static_cast<float>(n - hold) * downStep);
        s.ring[(from + static_cast<unsigned>(n)) % ringSize] += y;
    }
}

void Lama::glitchBlock(float* left, float* right, unsigned int frames, float amount)
{
    const bool hold = get(glitchHold) >= 0.5f;
    const double beats = glitchBeats[std::clamp(static_cast<int>(get(glitchRate) + 0.5f), 0, 3)];
    const double perFrame = tPerFrame > 0.0 ? tPerFrame : 2.0 / static_cast<double>(rate);   // 120 when nothing says
    const double from = tRunning ? tBeat : freeBeat;
    const int sliceFrames = std::max(256, static_cast<int>(beats / perFrame));
    const unsigned size = static_cast<unsigned>(tapeL.size());
    const auto begin = [&](int which) {
        trick = which;
        into = 0;
        trickBase = tapeAt;
        trickLength = std::max(128, sliceFrames >> (which == repeat ? 1 + static_cast<int>(dice(seed) * 2.99f) : 0));
        brakeAt = 0.0f;
        brakeSpeed = 1.0f;
        crushEvery = 6 + static_cast<int>(dice(seed) * 26.0f);
        crushIn = 0;
    };
    float lastL = crushL, lastR = crushR;   // where it was, to go on from without a click
    for (unsigned int i = 0; i < frames; ++i) {
        const long long now = static_cast<long long>(std::floor((from + static_cast<double>(i) * perFrame) / beats));
        const bool boundary = now != slice;
        slice = now;
        const int was = trick;
        if (hold && !holdWas) {   // FREEZE: what is there now, over and over
            begin(repeat);
            trickLength = std::max(128, sliceFrames / 2);
        } else if (!hold && (boundary || holdWas)) {
            const bool any = amount > 0.001f && dice(seed) < amount;
            begin(any ? 1 + static_cast<int>(dice(seed) * (static_cast<float>(tricks) - 1.001f)) : static_cast<int>(none));
        }
        holdWas = hold;
        tapeL[tapeAt] = left[i];
        tapeR[tapeAt] = right[i];
        float l = left[i], r = right[i];
        const auto tape = [&](unsigned p) { l = tapeL[p % size], r = tapeR[p % size]; };
        bool jumped = was != none || trick != none ? into == 0 : false;
        switch (trick) {
        case repeat:
            tape(trickBase + static_cast<unsigned>(into % trickLength));
            jumped = jumped || into % trickLength == 0;
            break;
        case reverse: tape(trickBase + size - 1u - static_cast<unsigned>(into % static_cast<int>(size / 2))); break;
        case crush:
            if (crushIn-- <= 0) {
                crushIn = crushEvery;
                crushL = std::round(l * 24.0f) / 24.0f;
                crushR = std::round(r * 24.0f) / 24.0f;
            }
            l = crushL, r = crushR;
            break;
        case brake: {
            const unsigned p = static_cast<unsigned>(brakeAt);
            const float x = brakeAt - static_cast<float>(p);
            l = tapeL[(trickBase + p) % size] * (1.0f - x) + tapeL[(trickBase + p + 1) % size] * x;
            r = tapeR[(trickBase + p) % size] * (1.0f - x) + tapeR[(trickBase + p + 1) % size] * x;
            if (into == 0) l = left[i], r = right[i];
            brakeAt += brakeSpeed;
            brakeSpeed = std::max(0.0f, 1.0f - static_cast<float>(into) / static_cast<float>(sliceFrames));
            break;
        }
        case chop:
            if (into * 8 / sliceFrames % 2) l = r = 0.0f;
            jumped = jumped || into * 8 / sliceFrames != (into - 1) * 8 / sliceFrames;
            break;
        default: break;
        }
        ++into;
        if (++tapeAt >= size) tapeAt = 0;
        // over a jump: from where it was, in about a millisecond
        if (jumped) tapJump[0] = lastL - l, tapJump[1] = lastR - r;
        l += tapJump[0], r += tapJump[1];
        tapJump[0] *= jumpFall, tapJump[1] *= jumpFall;
        lastL = left[i] = l;
        lastR = right[i] = r;
    }
    if (trick != crush) crushL = lastL, crushR = lastR;
    glitchLed.store(trick, std::memory_order_relaxed);
}

bool Lama::render(float* left, float* right, unsigned int frames)
{
    const bool powered = on.load(std::memory_order_relaxed);
    if (panic.exchange(false, std::memory_order_acq_rel)) heldCount = 0, seq.keysUp();
    keys.peek([this](const soviet::KeyQueue::Event& k) { seq.key(k.on, k.note); });
    seq.begin(&controls[static_cast<std::size_t>(sqKnobs)], rate);
    const bool driving = powered && seq.driving();
    soviet::KeyQueue::Event e;
    while (keys.pop(e)) {
        if (driving) {
            if (e.on) seq.keyShift(std::clamp(static_cast<int>(e.note) - 48, -36, 36));
            continue;
        }
        // the last key struck sings; let go of, the one before it
        int kept = 0;
        for (int k = 0; k < heldCount; ++k)
            if (held[static_cast<std::size_t>(k)] != e.note) held[static_cast<std::size_t>(kept++)] = held[static_cast<std::size_t>(k)];
        heldCount = kept;
        if (e.on) {
            if (heldCount == static_cast<int>(held.size())) {
                std::copy(held.begin() + 1, held.end(), held.begin());
                --heldCount;
            }
            held[static_cast<std::size_t>(heldCount++)] = e.note;
        }
    }
    if (!powered || driving) heldCount = 0;
    const bool pad = powered && !driving && this->get(padOn) >= 0.5f;
    if (!pad && !driving && heldCount == 0 && stage == idle && quiet > 1.5f && (this->get(glitchHold) < 0.5f || !powered)) {
        for (unsigned int i = 0; i < frames; ++i) seq.sample(i);
        seq.end();
        gateLed.store(false, std::memory_order_relaxed);
        levelLed.store(0.0f, std::memory_order_relaxed);
        glitchLed.store(none, std::memory_order_relaxed);
        return false;
    }

    // what the pages add holds for the block; a step that falls in it is heard from the next chunk on
    const auto knobs = [&] {
        modOff.fill(0.0f);
        seq.addTo(modOff.data(), destKnobs());
    };
    knobs();
    const auto get = [this](int c) { return std::clamp(this->get(c) + modOff[static_cast<std::size_t>(c)], 0.0f, 1.0f); };
    const auto sw = [this](int c) { return static_cast<int>(this->get(c) + 0.5f); };
    const int voices = std::clamp(sw(choir) + 1, 1, singers);
    const float shift = 12.0f * static_cast<float>(sw(octave) - 2);
    const double perFrame = tPerFrame > 0.0 ? tPerFrame : 2.0 / static_cast<double>(rate);
    const float smooth = 1.0f - std::exp(-static_cast<float>(chunk) / (0.004f * rate));
    std::array<float, chunk> voiceL{}, voiceR{};
    const std::size_t chorSize = chorL.size();
    double heardBeat = tRunning ? tBeat : freeBeat;
    float peak = 0.0f;

    for (unsigned int start = 0; start < frames; start += chunk) {
        const unsigned int n = std::min<unsigned int>(chunk, frames - start);
        // the notes: the sequencer's, the pad's or the keys'
        bool trig = false;
        for (unsigned int i = 0; i < n; ++i) trig = seq.sample(start + i) || trig;
        const bool was = gate;
        if (driving) {
            gate = seq.gate();
            target = 48.0f + seq.semis();
            knobs();
        } else if (pad) {
            gate = true;
            target = padNote(this->get(padX));
        } else {
            gate = heldCount > 0;
            if (gate) target = static_cast<float>(held[static_cast<std::size_t>(heldCount - 1)]);
        }
        if (!powered) gate = false;
        if (gate && (!was || trig)) {
            if (env < 0.02f) pitch = target;   // nothing left of the last: no slide from it
            stage = rising;
            acid = 1.0f;
        } else if (!gate && was) stage = letting;
        const float dt = static_cast<float>(n) / rate;
        // the slide: at a constant rate; a finger on the pad is only smoothed
        const float slide = pad ? 0.0f : glideSeconds(get(glide));
        if (pad) pitch += (target - pitch) * (1.0f - std::exp(-dt / 0.02f));
        else if (slide <= 0.0f) pitch = target;
        else {
            const float most = 12.0f / slide * dt;
            pitch += std::clamp(target - pitch, -most, most);
        }
        // the vowel: the knob's or the pad's height, the wheel's, CHANT's
        const float depth = get(chantDepth);
        float swing = 0.0f;
        {
            const bool tempo = sw(chantSync) == 1;
            if (tempo) {
                const double b = heardBeat / beatsOf(get(chantRate));
                chantPhase = static_cast<float>(b - std::floor(b));
                const long long step = static_cast<long long>(std::floor(b * (sw(chantShape) == 2 ? 4.0 : 1.0)));
                if (step != chantStep) chantStep = step, chantHeld = dice(seed) * 2.0f - 1.0f;
            } else {
                chantPhase += chantHz(get(chantRate)) * dt;
                if (chantPhase >= 1.0f) chantPhase -= std::floor(chantPhase), chantHeld = dice(seed) * 2.0f - 1.0f;
            }
            switch (sw(chantShape)) {
            case 0: swing = std::sin(tau * chantPhase); break;
            case 1: swing = 1.0f - 2.0f * chantPhase; break;                                   // it closes: "ee-oh"
            case 2: swing = std::floor(chantPhase * 4.0f) * (2.0f / 3.0f) - 1.0f; break;       // four vowels, up
            default: swing = chantHeld; break;
            }
        }
        const float wheel = midiBend.load(std::memory_order_relaxed);
        const bool toPitch = sw(bendTo) == 1;
        bendNow += ((toPitch ? 2.0f * wheel : 0.0f) - bendNow) * smooth;
        vowelTo = std::clamp(get(vowel) + depth * 0.5f * swing + (toPitch ? 0.0f : 0.5f * wheel), 0.0f, 1.0f);
        vowelNow += (vowelTo - vowelNow) * (1.0f - std::exp(-dt / 0.012f));
        for (int k = 0; k < formants; ++k) hzOf[static_cast<std::size_t>(k)] = at(vowelHz, vowelNow, k);
        headNow += (get(head) - headNow) * smooth;
        // a consonant: at a note's start, and where a held note goes to another
        since += dt;
        if (gate && (!was || trig || (!pad && target != sungTarget))) {
            since = 0.0f;
            say = static_cast<lama::Say>(std::clamp(sw(says), 0, static_cast<int>(lama::Say::count) - 1));
            if (who != monk) throatOf.begin(seed ^ static_cast<std::uint32_t>(dice(seed) * 16777216.0f));
        }
        sungTarget = target;
        shut = shutAt(say, since);
        if (shut > 0.0f && who == monk) {   // the monk's formants set out from the consonant's
            static constexpr float from[3][formants] = {{360, 1250, 2700, 3300, 4000}, {200, 800, 2100, 3000, 3900}, {260, 1000, 2200, 3000, 3900}};
            for (int k = 0; k < formants; ++k) {
                float& f = hzOf[static_cast<std::size_t>(k)];
                f += (from[std::clamp(static_cast<int>(say) - 1, 0, 2)][k] - f) * shut;
            }
        }

        // the envelopes
        const float level0 = env;
        const float sus = get(sustain);
        const auto towards = [&](float to, float seconds) { env += (to - env) * (1.0f - std::exp(-dt * 4.0f / std::max(0.003f, seconds))); };
        switch (stage) {
        case rising:
            env += dt / std::max(0.003f, timeSeconds(get(attack)));
            if (env >= 1.0f) env = 1.0f, stage = falling;
            break;
        case falling: towards(sus, timeSeconds(get(decay))); break;
        case letting:
            towards(0.0f, timeSeconds(get(release)));
            if (env < 1e-4f) env = 0.0f, stage = idle;
            break;
        default: env = 0.0f; break;
        }
        acid *= std::exp(-dt * 3.0f / envSeconds(get(envDecay)));

        // the singers
        voiceL.fill(0.0f);
        voiceR.fill(0.0f);
        const bool sings = stage != idle || level0 > 0.0f;
        const float vib = get(vibDepth), vibSpeed = 1.5f * std::pow(6.0f, get(vibRate));
        const float size0 = std::exp2((headNow - 0.5f) * 1.3f);
        const float width = get(spread), cents = get(detune) * 40.0f, share = 1.0f / std::sqrt(static_cast<float>(voices));
        if (const int now = std::clamp(sw(singer), 0, static_cast<int>(people) - 1); now != who) who = now, hopAt = lama::Throat::hop;
        const bool recorded = who != monk;
        const lama::Voice* const voice = recorded ? &lama::Voice::of(who - 1) : nullptr;
        const bool rough = recorded && voice->rough();
        if (recorded && sings && hopAt >= lama::Throat::hop) {
            hopAt = 0;
            lama::Throat::Mouth m;
            m.vowel = vowelNow, m.note = pitch + shift + bendNow, m.hz = std::clamp(440.0f * std::exp2((m.note - 69.0f) / 12.0f), 16.0f, 4000.0f);
            m.head = size0, m.breath = get(breath), m.throat = get(throat), m.say = say, m.since = since, m.voices = voices;
            for (int v = 0; v < voices; ++v) {
                const std::size_t i = static_cast<std::size_t>(v);
                const float place = voices > 1 ? 2.0f * static_cast<float>(v) / static_cast<float>(voices - 1) - 1.0f : 0.0f, angle = (0.5f + 0.5f * place * width) * pi * 0.5f;
                m.detune[i] = place * cents * 0.03f + vib * vib * 1.2f * std::sin(tau * (choirs[i].vib + 0.17f * static_cast<float>(v)));
                m.left[i] = std::cos(angle) * 1.414f * share, m.right[i] = std::sin(angle) * 1.414f * share;
            }
            throatOf.next(*voice, m);
        }
        for (int v = 0; v < singers; ++v) {
            Singer& s = choirs[static_cast<std::size_t>(v)];
            const float place = voices > 1 ? 2.0f * static_cast<float>(v) / static_cast<float>(voices - 1) - 1.0f : 0.0f;   // -1..1
            if (sings && v < voices) {
                if (--s.driftIn <= 0) s.driftIn = static_cast<int>(rate * (0.1f + 0.2f * dice(s.seed))) / chunk, s.driftTo = dice(s.seed) * 2.0f - 1.0f, s.jitter = 0.88f + 0.24f * dice(s.seed);
                s.drift += (s.driftTo - s.drift) * 0.02f;
                s.vib += vibSpeed * s.jitter * dt;
                s.vib -= std::floor(s.vib);
                const float semis = pitch + shift + bendNow + (vib * vib * 1.2f + 0.02f) * std::sin(tau * (s.vib + 0.17f * static_cast<float>(v))) +
                                    0.05f * s.drift + place * cents * 0.01f + (recorded ? 0.01f * throatOf.cents(v) : 0.0f);
                const float hz = std::clamp(440.0f * std::exp2((semis - 69.0f) / 12.0f), 16.0f, 4000.0f);
                const double step = static_cast<double>(hz / rate);
                for (unsigned int i = 0; i < n && !rough; ++i) {
                    s.phase += step;
                    if (s.phase >= 1.0) {
                        s.phase -= std::floor(s.phase);
                        if (recorded) throatOf.burst(s.ring.data(), ringSize - 1, ringAt + i, static_cast<float>(s.phase / step), 1.0f + 0.05f * width * place);
                        else grain(s, ringAt + i, static_cast<float>(s.phase / step), hz, size0 * (1.0f + 0.05f * width * place), get(breath), get(throat));
                    }
                }
            }
            const float angle = (0.5f + 0.5f * place * width) * pi * 0.5f;
            const float gl = std::cos(angle) * 1.414f * share, gr = std::sin(angle) * 1.414f * share;
            for (unsigned int i = 0; i < n; ++i) {
                float& cell = s.ring[(ringAt + i) % ringSize];
                voiceL[i] += cell * gl;
                voiceR[i] += cell * gr;
                cell = 0.0f;
            }
        }
        ringAt = (ringAt + n) % ringSize;
        if (recorded && sings) {
            for (unsigned int i = 0; i < n; ++i) voiceL[i] += throatOf.bedL(hopAt + static_cast<int>(i)), voiceR[i] += throatOf.bedR(hopAt + static_cast<int>(i));
            hopAt += static_cast<int>(n);
        }

        // the wave under it, an octave down; the filter; the chorus
        const float waveTo = get(wave), waveHz = 440.0f * std::exp2((pitch + shift + bendNow - 12.0f - 69.0f) / 12.0f);
        const bool square = sw(waveShape) == 1;
        const double waveStep = static_cast<double>(std::min(waveHz / rate, 0.2f));
        cutNow += (get(cutoff) - cutNow) * smooth;
        resNow += (get(reso) - resNow) * smooth;
        driveNow += (get(drive) - driveNow) * smooth;
        const float open = std::min(cutoffHz(cutNow) * std::exp2(6.0f * get(envAmt) * acid), std::min(18000.0f, rate * 0.4f));
        const float g = 1.0f - std::exp(-pi * open / rate), k = 4.3f * resNow;
        const float push = 1.0f + 9.0f * driveNow * driveNow, pull = (1.0f + 0.55f * k) / std::pow(push, 0.62f);
        // wide open it is not there at all: a voice needs its air
        const float through = std::clamp((cutNow - 0.92f) * 12.5f, 0.0f, 1.0f) * std::clamp(1.0f - 4.0f * resNow, 0.0f, 1.0f) * std::clamp(1.0f - 4.0f * driveNow, 0.0f, 1.0f);
        const float chorusTo = get(chorus);
        for (unsigned int i = 0; i < n; ++i) {
            const float x = static_cast<float>(i + 1) / static_cast<float>(n), amp = level0 + (env - level0) * x;
            waveNow += (waveTo - waveNow) * 0.002f;
            chorusNow += (chorusTo - chorusNow) * 0.002f;
            wavePhase += waveStep;
            if (wavePhase >= 1.0) wavePhase -= 1.0;
            const float p = static_cast<float>(wavePhase), d = static_cast<float>(waveStep);
            float saw = 2.0f * p - 1.0f - blep(p, d);
            if (square) {
                const float q = p >= 0.5f ? p - 0.5f : p + 0.5f;
                saw = (p < 0.5f ? 1.0f : -1.0f) + blep(p, d) - blep(q, d);
            }
            saw *= 0.24f * waveNow;
            const float inL = (voiceL[i] + saw) * amp, inR = (voiceR[i] + saw) * amp;
            float l = ladderL.run(inL * push, g, k) * pull, r = ladderR.run(inR * push, g, k) * pull;
            l += (inL - l) * through;
            r += (inR - r) * through;
            // two lines swept against each other
            chorPhase += 0.55f / rate;
            if (chorPhase >= 1.0f) chorPhase -= 1.0f;
            chorL[chorAt] = l;
            chorR[chorAt] = r;
            const float tri = chorPhase < 0.5f ? 4.0f * chorPhase - 1.0f : 3.0f - 4.0f * chorPhase;
            const auto line = [&](const std::vector<float>& b, float ms) {
                const float back = ms * 0.001f * rate, at = static_cast<float>(chorAt) - back + static_cast<float>(chorSize);
                const std::size_t a = static_cast<std::size_t>(at);
                const float f = at - static_cast<float>(a);
                return b[a % chorSize] * (1.0f - f) + b[(a + 1) % chorSize] * f;
            };
            const float cl = line(chorL, 7.5f + 3.2f * tri), cr = line(chorR, 7.5f - 3.2f * tri);
            if (++chorAt >= chorSize) chorAt = 0;
            left[start + i] = l + chorusNow * 0.8f * cl;
            right[start + i] = r + chorusNow * 0.8f * cr;
        }
        heardBeat += perFrame * static_cast<double>(n);
    }

    jumpFall = std::exp(-1.0f / (0.0009f * rate));
    glitchBlock(left, right, frames, get(glitch));

    // the echo: two times that do not agree
    {
        float seconds = echoSeconds(get(echoTime)), other = seconds * unevenness;
        if (sw(echoSync) == 1) {
            seconds = static_cast<float>(beatsOf(get(echoTime)) / perFrame) / rate;
            other = seconds * 1.5f;
        }
        const float most = static_cast<float>(echoL.size()) - 4.0f;
        const float toL = std::min(seconds * rate, most), toR = std::min(other * rate, most);
        if (tapL <= 0.0f) tapL = toL, tapR = toR;
        const float follow = 1.0f - std::exp(-1.0f / (0.06f * rate)), tone = 1.0f - std::exp(-tau * 5200.0f / rate);
        const float wet = get(echo), back = 0.94f * get(echoBack), volTo = get(volume) * get(volume) * 1.35f;
        const float block = std::exp(-tau * 18.0f / rate);
        const unsigned size = static_cast<unsigned>(echoL.size());
        const auto tap = [&](const std::vector<float>& b, float backBy) {
            const unsigned whole = static_cast<unsigned>(backBy);
            const float f = backBy - static_cast<float>(whole);
            const unsigned a = (echoAt + size - whole) % size;
            return b[a] * (1.0f - f) + b[(a + size - 1u) % size] * f;
        };
        for (unsigned int i = 0; i < frames; ++i) {
            tapL += (toL - tapL) * follow;
            tapR += (toR - tapR) * follow;
            echoNow += (wet - echoNow) * 0.002f;
            backNow += (back - backNow) * 0.002f;
            volNow += (volTo - volNow) * 0.002f;
            const float el = tap(echoL, tapL), er = tap(echoR, tapR);
            toneL += (el - toneL) * tone;
            toneR += (er - toneR) * tone;
            echoL[echoAt] = softTanh(left[i] + backNow * toneL);
            echoR[echoAt] = softTanh(right[i] + backNow * toneR);
            if (++echoAt >= size) echoAt = 0;
            const float l = left[i] + echoNow * el, r = right[i] + echoNow * er;
            dcL = block * (dcL + l - dcInL), dcInL = l;
            dcR = block * (dcR + r - dcInR), dcInR = r;
            left[i] = softTanh(dcL * volNow);
            right[i] = softTanh(dcR * volNow);
            peak = std::max(peak, std::max(std::fabs(left[i]), std::fabs(right[i])));
        }
    }
    freeBeat = tRunning ? tBeat + perFrame * static_cast<double>(frames) : freeBeat + perFrame * static_cast<double>(frames);
    quiet = peak > 2e-4f || gate ? 0.0f : quiet + static_cast<float>(frames) / rate;
    level = std::max(env * std::min(1.0f, peak * 3.0f), level * std::exp(-static_cast<float>(frames) / (0.12f * rate)));
    gateLed.store(gate, std::memory_order_relaxed);
    vowelLed.store(vowelNow, std::memory_order_relaxed);
    pitchLed.store(pitch + shift + bendNow, std::memory_order_relaxed);
    levelLed.store(std::min(1.0f, level), std::memory_order_relaxed);
    seq.end();
    return true;
}
