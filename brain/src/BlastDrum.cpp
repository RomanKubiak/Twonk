#include "BlastDrum.hpp"

#include "ymfm_opl.h"   // its OPL3 engine is instantiated in ymfm_opl.cpp, for this file

#include <algorithm>
#include <cmath>

/// @file BlastDrum.cpp
/// @brief A Blast Beats voice: an OPL3 rhythm instrument and the firmware that moves its registers.

namespace {

constexpr double chipRate = 14318181.0 / 288.0;  ///< The OPL3's sample rate on its 14.318 MHz clock.
constexpr int controlSamples = 50;               ///< Chip samples between register updates: ~1 ms.
constexpr float outputGain = 0.8f / 16384.0f;    ///< One rhythm operator at full level peaks near 0.8.
constexpr int silentSamples = 4096;              ///< Chip samples of silence before the voice rests.
constexpr int attackGraceSamples = 160000;       ///< A held key may start silent (slow attack) this long.
// The firmware's pitch: a number moved every 5 ms by up to 20 (FALL at an end), clamped to
// 90..4023, half of it the F-number, on block 0 - the drum channels' block is never written.
constexpr float hzPerFnum = static_cast<float>(chipRate / 1048576.0);  ///< One F-number step on block 0.
constexpr float maxFallFnumRate = 2000.0f;       ///< F-number steps a second at the top of FALL.
constexpr float lowestHz = 45.0f * hzPerFnum;    ///< Where a fall stops (F-number 45): 2.1 Hz.
constexpr float highestHz = 1023.0f * hzPerFnum; ///< Where a rise stops (F-number 1023): 48.5 Hz.
constexpr float maxMultFallRate = 62.5f;         ///< MULT steps a second at the top of MULT FALL (20/64 per 5 ms).
constexpr float maxTremoloSteps = 32.0f;         ///< TL steps (0.75 dB) at full tremolo: 24 dB.
constexpr float maxVibratoSemitones = 12.0f;     ///< Vibrato swing at full depth.
constexpr float wiggleSemitones = 7.0f;          ///< Pitch spread of a full wiggle.
constexpr std::uint32_t allRhythm = (1u << 6) | (1u << 7) | (1u << 8);

/// @brief Where an instrument lives on the chip. Slots are register offsets of the operators.
struct Layout {
    int primarySlot;    ///< The operator heard (its envelope and waveform).
    int primaryChannel; ///< The channel TUNE sets.
    int multSlot;       ///< The operator MULT sets (the snare's is operator 13).
    int secondSlot;     ///< BD modulator, or the HAT / CYM phase partner; -1: none.
    int secondChannel;  ///< The channel TUNE 2 sets; -1: none.
    int keyBit;         ///< Its bit in register 0xBD.
    std::uint32_t mask; ///< The channels clocked for it.
};

constexpr Layout layouts[BlastDrum::instrumentCount] = {
    {0x13, 6, 0x13, 0x10, -1, 0x10, 1u << 6},              // BD: op 15, modulated by op 12
    {0x14, 7, 0x11, -1, -1, 0x08, 1u << 7},                // SD: op 16, phase from op 13
    {0x12, 8, 0x12, -1, -1, 0x04, 1u << 8},                // TOM: op 14
    {0x11, 7, 0x11, 0x15, 8, 0x01, (1u << 7) | (1u << 8)}, // HAT: op 13 with op 17
    {0x15, 8, 0x15, 0x11, 7, 0x02, (1u << 7) | (1u << 8)}, // CYM: op 17 with op 13
};

constexpr int drillHits[BlastDrum::drillCount] = {1, 2, 3, 4, 6, 8};

/// @brief The YMF262 with what a single rhythm voice needs: only its channels clocked, and its
///        own output read on its own.
class DrumChip : public ymfm::ymf262 {
public:
    explicit DrumChip(ymfm::ymfm_interface& intf) : ymfm::ymf262(intf) {}

    /// @brief One chip sample of the channels in @p mask.
    std::int32_t step(std::uint32_t mask)
    {
        m_fm.clock(mask);
        output_data out;
        out.clear();
        m_fm.output(out, 0, 32767, mask);
        return out.data[0];
    }
    void reg(int address, int data) { write(0, static_cast<std::uint8_t>(address)), write(1, static_cast<std::uint8_t>(data)); }
    void regHigh(int address, int data) { write(2, static_cast<std::uint8_t>(address)), write(3, static_cast<std::uint8_t>(data)); }
};

/// @brief A low frequency oscillator stepped by the firmware: eight shapes and two random ones.
struct Lfo {
    float phase = 0.0f, from = 0.0f, to = 0.0f, value = 0.0f;

    void reset(float first, float second)
    {
        phase = 0.0f;
        from = first;
        to = second;
        value = shapeValue(0);
    }

    template <typename Random>
    void advance(float hz, float dt, int shape, Random random)
    {
        phase += hz * dt;
        while (phase >= 1.0f) {
            phase -= 1.0f;
            from = to;
            to = random();
        }
        value = shapeValue(shape);
    }

    float shapeValue(int shape) const
    {
        const float p = phase;
        switch (shape) {
        case 1: return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;           // triangle
        case 2: return 2.0f * p - 1.0f;                                       // saw up
        case 3: return 1.0f - 2.0f * p;                                       // saw down
        case 4: return p < 0.5f ? 1.0f : -1.0f;                               // square
        case 5: return p < 0.25f ? 1.0f : -1.0f;                              // pulse
        case 6: return 2.0f * p * p * p - 1.0f;                               // exponential rise
        case 7: { const float q = 1.0f - p; return 2.0f * q * q * q - 1.0f; } // exponential fall
        case 8: return from;                                                  // stepped random
        case 9: return from + (to - from) * (0.5f - 0.5f * std::cos(3.14159265f * p));  // smooth random
        default: return std::sin(6.2831853f * p);                             // sine
        }
    }
};

}  // namespace

/// @brief The chip, the settings it plays and the firmware's state.
struct BlastDrum::Impl : ymfm::ymfm_interface {
    DrumChip chip;
    Settings settings;
    Hit current;
    int instrument = bassDrum;  ///< Latched at the hit: the chip's wiring does not change mid-sound.

    double step = chipRate / 48000.0;
    double resamplePhase = 1.0;
    float previous = 0.0f, next = 0.0f;
    float rate = 48000.0f;

    bool keyOn = false, idle = true, frozen = false;
    std::uint32_t gate = 0, drillLeft = 0, drillInterval = 0, drillTimer = 0;
    std::uint32_t sinceHit = 0, freezeFrames = 0;
    int control = 0, silent = 0, sinceStrike = 0;
    int hitAttenuation = 0;

    float fallHz = 0.0f;     ///< How far the channel frequency has fallen (negative: risen).
    float multSteps = 0.0f;  ///< How far the multiplier has fallen, in MULT steps (negative: risen).
    Lfo tremolo, vibrato;
    float wiggleSemis = 0.0f, wiggleMod = 0.0f;
    int wiggleMult = 0, wiggleDecay = 0;
    std::uint32_t rng = 0x6D2B79F5u;

    Impl() : chip(*this)
    {
        chip.reset();
        chip.regHigh(0x05, 0x01);  // OPL3 mode: all eight waveforms
        chip.reg(0xBD, 0x20);      // rhythm mode, nothing keyed
        for (int c = 6; c <= 8; ++c)
            chip.reg(0xC0 + c, 0x10);  // out on A only: the one output read
    }

    float random()
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float>(static_cast<std::int32_t>(rng)) * (1.0f / 2147483648.0f);
    }

    /// @brief A decay setting with the hit's offset and the wiggle, unless it never decays.
    int decayFor(int decay) const
    {
        if (decay >= 15) return 15;
        return std::clamp(decay + static_cast<int>(std::lround(current.decay * 8.0f)) + wiggleDecay, 0, 14);
    }

    void writeFrequency(int channel, float hz)
    {
        hz = std::clamp(hz, 0.05f, 6200.0f);
        int block = 0, fnum = 0;
        for (block = 0; block < 8; ++block) {
            fnum = static_cast<int>(std::lround(hz * std::pow(2.0, 20 - block) / chipRate));
            if (fnum < 1024) break;
        }
        block = std::min(block, 7);
        fnum = std::clamp(fnum, 0, 1023);
        chip.reg(0xA0 + channel, fnum & 0xFF);
        chip.reg(0xB0 + channel, (block << 2) | (fnum >> 8));  // no key bit: rhythm channels key from 0xBD
    }

    void writeOperator(int slot, int mult, int tl, int attack, int decay, int wave)
    {
        const bool open = decay >= 15;
        const int ar = 15 - std::clamp(attack, 0, 14);
        const int dr = open ? 0 : 15 - std::clamp(decay, 0, 14);
        chip.reg(0x20 + slot, (open ? 0x20 : 0x00) | (mult & 15));            // EG type: held while keyed
        chip.reg(0x40 + slot, std::clamp(tl, 0, 63));
        chip.reg(0x60 + slot, (ar << 4) | dr);
        chip.reg(0x80 + slot, open ? 0x07 : (0xF0 | dr));                    // falls to silence; released as it decays
        chip.reg(0xE0 + slot, wave & 7);
    }

    /// @brief Everything the firmware writes, from the settings and where the effects are now.
    void writeRegisters()
    {
        const Settings& s = settings;
        const Layout& l = layouts[instrument];
        const float semis = current.pitch + s.bend + vibrato.value * s.vibDepth * maxVibratoSemitones + wiggleSemis;
        writeFrequency(l.primaryChannel, (s.tuneHz - fallHz) * std::exp2(semis / 12.0f));
        if (l.secondChannel >= 0)
            writeFrequency(l.secondChannel, s.modTuneHz * std::exp2(semis / 12.0f));

        // as the firmware's MULT number: the first sliver of a fall already takes a step off
        const int fallen = static_cast<int>(std::ceil(multSteps));
        const bool partner = l.secondSlot >= 0;
        // the multiplier fall moves the second operator, or MULT itself where there is none
        const int mult = std::clamp(s.mult + wiggleMult - (partner ? 0 : fallen), 0, 15);
        const int secondMult = std::clamp(s.modMult - fallen, 0, 15);

        int wave = s.wave & 7;
        if (instrument == snare && wave >= 3 && wave <= 5) wave = 2;  // they silence the snare: the firmware plays 2 instead
        const float trem = 0.5f * (tremolo.value + 1.0f) * s.tremDepth * maxTremoloSteps;
        const int tl = 63 - s.level + hitAttenuation + static_cast<int>(std::lround(trem));
        writeOperator(l.primarySlot, l.multSlot == l.primarySlot ? mult : 1, tl, s.attack, decayFor(s.decay), wave);
        if (l.multSlot != l.primarySlot)
            chip.reg(0x20 + l.multSlot, mult);

        if (instrument == bassDrum) {
            const int modTl = 63 - s.modLevel - static_cast<int>(std::lround(current.bright * 32.0f - wiggleMod));
            writeOperator(l.secondSlot, secondMult, modTl, s.modAttack, decayFor(s.modDecay), s.modWave);
            chip.reg(0xC0 + l.primaryChannel, 0x10 | ((s.feedback & 7) << 1));
        } else if (partner) {
            chip.reg(0x20 + l.secondSlot, secondMult);
        }
    }

    void writeKey() { chip.reg(0xBD, 0x20 | (keyOn ? layouts[instrument].keyBit : 0)); }

    /// @brief Key the instrument from the start: off for one chip sample first, so it attacks again
    ///        (even if the key was released this very frame - the chip must see it low).
    void strike()
    {
        keyOn = false;
        writeKey();
        chip.step(allRhythm);
        fallHz = multSteps = 0.0f;
        tremolo.reset(random(), random());
        vibrato.reset(random(), random());
        control = sinceStrike = silent = 0;
        frozen = false;
        sinceHit = 0;
        writeRegisters();
        keyOn = true;
        writeKey();
        idle = false;
    }

    /// @brief A firmware update, @p dt seconds after the last.
    void tick(float dt)
    {
        const Settings& s = settings;
        // the fall is linear in F-number, as the firmware's; a TUNE above block 0's range falls in
        // proportion, as if on its own block
        const float scale = std::max(1.0f, s.tuneHz / highestHz);
        const float low = std::min(lowestHz * scale, s.tuneHz), high = std::max(highestHz * scale, s.tuneHz);
        fallHz += s.fall * std::fabs(s.fall) * maxFallFnumRate * hzPerFnum * scale * dt;
        fallHz = std::clamp(fallHz, s.tuneHz - high, s.tuneHz - low);
        multSteps = std::clamp(multSteps + s.modFall * std::fabs(s.modFall) * maxMultFallRate * dt, -16.0f, 16.0f);
        tremolo.advance(s.tremRate, dt, s.tremShape, [this] { return random(); });
        vibrato.advance(s.vibRate, dt, s.vibShape, [this] { return random(); });
        writeRegisters();
    }

    float pull()
    {
        if (!frozen && ++control >= controlSamples) {
            control = 0;
            tick(static_cast<float>(controlSamples / chipRate));
        }
        const std::int32_t value = chip.step(layouts[instrument].mask);
        if (sinceStrike < attackGraceSamples) ++sinceStrike;
        silent = std::abs(value) <= 1 ? silent + 1 : 0;
        if (silent >= silentSamples && drillLeft == 0 && (!keyOn || sinceStrike >= attackGraceSamples)) {
            if (keyOn && !frozen) {
                keyOn = false;
                writeKey();
            }
            idle = true;
        }
        return static_cast<float>(value) * outputGain;
    }
};

BlastDrum::BlastDrum() : impl(std::make_unique<Impl>()) {}

BlastDrum::~BlastDrum() = default;

void BlastDrum::setSampleRate(unsigned int rate)
{
    if (rate == 0) return;
    impl->rate = static_cast<float>(rate);
    impl->step = chipRate / static_cast<double>(rate);
}

void BlastDrum::update(const Settings& settings)
{
    impl->settings = settings;
}

void BlastDrum::hit(const Settings& settings, const Hit& hit)
{
    Impl& m = *impl;
    // the wiring changes only between sounds: release whatever the last instrument held
    if (m.keyOn && settings.instrument != m.instrument) {
        m.keyOn = false;
        m.writeKey();
    }
    m.settings = settings;
    m.current = hit;
    m.instrument = std::clamp(settings.instrument, 0, instrumentCount - 1);
    m.hitAttenuation = hit.level <= 0.001f ? 63 : std::clamp(static_cast<int>(std::lround(-20.0f * std::log10(hit.level) / 0.75f)), 0, 63);

    const float w = std::clamp(settings.wiggle, 0.0f, 1.0f);
    m.wiggleSemis = w > 0.0f ? m.random() * w * wiggleSemitones : 0.0f;
    m.wiggleMult = w > 0.0f ? static_cast<int>(std::lround(m.random() * w * 3.0f)) : 0;
    m.wiggleDecay = w > 0.0f ? static_cast<int>(std::lround(m.random() * w * 3.0f)) : 0;
    m.wiggleMod = w > 0.0f ? m.random() * w * 16.0f : 0.0f;

    const int hits = drillHits[std::clamp(settings.drill, 0, drillCount - 1)];
    const std::uint32_t whole = std::max<std::uint32_t>(hit.gate, 1u);
    if (hits > 1) {
        m.drillInterval = std::max<std::uint32_t>(1u, whole / static_cast<std::uint32_t>(hits));
        m.drillLeft = static_cast<std::uint32_t>(hits - 1);
        m.drillTimer = m.drillInterval;
        m.gate = m.drillInterval;
    } else {
        m.drillLeft = 0;
        m.gate = hit.gate;
    }
    m.freezeFrames = settings.freezeSeconds > 0.0f ? std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(settings.freezeSeconds * m.rate)) : 0u;
    m.strike();
}

void BlastDrum::process(float* out, unsigned int frames)
{
    Impl& m = *impl;
    for (unsigned int i = 0; i < frames; ++i) {
        if (m.idle) {
            m.previous = m.next = 0.0f;
            out[i] = 0.0f;
            continue;
        }
        if (!m.frozen && m.freezeFrames > 0 && ++m.sinceHit >= m.freezeFrames)
            m.frozen = true;  // the firmware lets go of the chip: pitch, LFOs and key stay put
        if (!m.frozen) {
            if (m.gate > 0 && --m.gate == 0 && m.keyOn) {
                m.keyOn = false;
                m.writeKey();
            }
            if (m.drillLeft > 0 && --m.drillTimer == 0) {
                --m.drillLeft;
                m.drillTimer = m.drillInterval;
                m.gate = m.drillInterval;
                m.strike();
            }
        }
        m.resamplePhase += m.step;
        while (m.resamplePhase >= 1.0) {
            m.resamplePhase -= 1.0;
            m.previous = m.next;
            m.next = m.pull();
        }
        out[i] = m.previous + (m.next - m.previous) * static_cast<float>(m.resamplePhase);
    }
}

bool BlastDrum::sounding() const
{
    return !impl->idle;
}
