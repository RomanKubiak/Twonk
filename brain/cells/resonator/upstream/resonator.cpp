// Resonator: Mutable Instruments Rings as a plugin.
//
// Rings renders in blocks of 24 frames at 48 kHz, the hardware's codec
// rate, and reads its knobs and CVs once per block, as the firmware does
// (cv_scaler.cc). The host's audio input (summed to mono) is the IN
// jack; the ODD and EVEN outputs are the plugin's two channels. Both are
// resampled when the host runs at another rate. Rings is polyphonic
// itself (the Polyphony button): the plugin plays it as the module, one
// part, with MIDI notes as V/Oct and strums.

#include "DistrhoPlugin.hpp"

#include "rings/dsp/part.h"
#include "rings/dsp/strummer.h"
#include "rings/dsp/string_synth_part.h"

#include "mb_arena.h"
#include "mb_fifo.h"
#include "mb_resample.h"
#include "mb_safe.h"

#include "resonator_params.h"

#include <math.h>
#include <new>

START_NAMESPACE_DISTRHO

static const double RS_RATE = 48000.0;
static const int RS_BLOCK = 24;
static const int RS_REVERB_WORDS = 32768;

// CV inputs. The ADC reads the jacks inverted, with 0 V at the
// calibration offset (settings.cc: 0.505, a 10 V reference through 120k
// into 20k feedback); the schematic's CV inputs are 100k, so a volt is
// 0.2 V at the 3.3 V ADC: 0.0606 of its range (x3.3 at full
// attenuverter: 0.2 per volt, +-5 V spans the knob). As Physical Synth.
static const float RS_CV_UNIT = 20.0f / 100.0f / 3.3f;
static const float RS_BEND_RANGE = 2.0f;        // semitones
// rings.cc: the soft noise gate on the input.
static const float RS_NOISE_GATE = 0.00003f;
// Auto input: the IN jack counts as patched for this long after the
// input last rose above the noise gate.
static const int RS_AUTO_HOLD_BLOCKS = (int)(2.0 * RS_RATE / RS_BLOCK);
// The strummer's inhibit time (rings.cc: 10 ms): MIDI strums closer
// together than this wait their turn, so a chord arrives as a fast
// strum instead of losing notes.
static const int RS_STRUM_GAP_BLOCKS = (int)(0.01 * RS_RATE / RS_BLOCK) + 1;
static const int RS_QUEUE = 16;

class Resonator : public Plugin {
public:
    Resonator()
        : Plugin(RS_PARAM_COUNT, 0, 0)
    {
        for (int i = 0; i < RS_PARAM_COUNT; ++i) {
            Parameter p;
            initParameter(i, p);
            values[i] = p.ranges.def;
        }

        // The arena hands out zeroed memory, as the hardware's globals.
        mb_arena_init(&dsp_arena, sizeof(rings::Part) + sizeof(rings::StringSynthPart)
                                  + sizeof(rings::Strummer) + RS_REVERB_WORDS * 2 + 1024);
        uint16_t* reverb = MB_ARENA_NEW(&dsp_arena, uint16_t, RS_REVERB_WORDS);
        part = new (mb_arena_alloc(&dsp_arena, sizeof(rings::Part))) rings::Part();
        synth = new (mb_arena_alloc(&dsp_arena, sizeof(rings::StringSynthPart))) rings::StringSynthPart();
        strummer = new (mb_arena_alloc(&dsp_arena, sizeof(rings::Strummer))) rings::Strummer();
        strummer->Init(0.01f, rings::kSampleRate / rings::kMaxBlockSize);
        part->Init(reverb);
        synth->Init(reverb);
        apply_settings();

        for (int i = 0; i < RS_LP_COUNT; ++i)
            lp[i] = raw_value(i);
        transpose_q = floorf(values[RS_FREQUENCY] * 60.0f + 0.5f);

        mb_arena_init(&io_arena, 0);
    }

    ~Resonator() override
    {
        part->~Part();
        synth->~StringSynthPart();
        strummer->~Strummer();
        mb_arena_free(&dsp_arena);
        mb_arena_free(&io_arena);
    }

protected:
    const char* getLabel() const override { return "Resonator"; }
    const char* getDescription() const override
    {
        return "Resonator, based on Mutable Instruments Rings.";
    }
    const char* getMaker() const override { return "Little Fish Audio"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(MB_VERSION_MAJOR, MB_VERSION_MINOR, MB_VERSION_PATCH); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
    }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        p.ranges.min = 0.0f;
        p.ranges.max = 1.0f;
        p.ranges.def = 0.5f;

        switch (index) {
        case RS_FREQUENCY:  knob(p, "Frequency", "frequency", 0.5f); break;
        case RS_STRUCTURE:  knob(p, "Structure", "structure", 0.5f); break;
        case RS_BRIGHTNESS: knob(p, "Brightness", "brightness", 0.5f); break;
        case RS_DAMPING:    knob(p, "Damping", "damping", 0.5f); break;
        case RS_POSITION:   knob(p, "Position", "position", 0.5f); break;
        case RS_BRIGHTNESS_AMT: knob(p, "Brightness Amount", "brightness_amount", 0.5f); break;
        case RS_FREQUENCY_AMT:  knob(p, "FM Amount", "fm_amount", 0.5f); break;
        case RS_DAMPING_AMT:    knob(p, "Damping Amount", "damping_amount", 0.5f); break;
        case RS_STRUCTURE_AMT:  knob(p, "Structure Amount", "structure_amount", 0.5f); break;
        case RS_POSITION_AMT:   knob(p, "Position Amount", "position_amount", 0.5f); break;
        case RS_POLYPHONY:
            p.name = "Polyphony"; p.symbol = "polyphony";
            p.hints |= kParameterIsInteger;
            p.ranges.min = 1.0f;
            p.ranges.max = 4.0f;
            p.ranges.def = 1.0f;
            break;
        case RS_MODEL: {
            p.name = "Resonator Model"; p.symbol = "model";
            p.hints |= kParameterIsInteger;
            p.ranges.max = RS_MODEL_COUNT - 1;
            p.ranges.def = 0.0f;
            static ParameterEnumerationValue v[RS_MODEL_COUNT];
            for (int i = 0; i < RS_MODEL_COUNT; ++i) {
                v[i].value = (float)i;
                v[i].label = rs_model_names[i];
            }
            p.enumValues.count = RS_MODEL_COUNT;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case RS_STRING_SYNTH:
            p.name = "String Synth"; p.symbol = "string_synth";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 0.0f;
            break;
        case RS_MIDI_STRUM:
            p.name = "MIDI Strum"; p.symbol = "midi_strum";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case RS_MIDI_PITCH:
            p.name = "MIDI Pitch"; p.symbol = "midi_pitch";
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            p.ranges.def = 1.0f;
            break;
        case RS_MARKS_TUNE:
        case RS_MARKS_OCTAVE:
            p.name = index == RS_MARKS_TUNE ? "In-Tune Marks" : "Octave Marks";
            p.symbol = index == RS_MARKS_TUNE ? "marks_tune" : "marks_octave";
            p.hints = kParameterIsBoolean | kParameterIsInteger | kParameterIsHidden;
            p.ranges.def = 1.0f;
            break;
        case RS_INPUT_MODE: {
            p.name = "Input"; p.symbol = "input_mode";
            p.hints |= kParameterIsInteger;
            p.ranges.max = RS_INPUT_MODE_COUNT - 1;
            p.ranges.def = RS_INPUT_AUTO;
            static ParameterEnumerationValue v[RS_INPUT_MODE_COUNT];
            for (int i = 0; i < RS_INPUT_MODE_COUNT; ++i) {
                v[i].value = (float)i;
                v[i].label = rs_input_mode_names[i];
            }
            p.enumValues.count = RS_INPUT_MODE_COUNT;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case RS_INPUT_GAIN:
            p.name = "Input Gain"; p.symbol = "input_gain"; p.unit = "dB";
            p.ranges.min = RS_INPUT_GAIN_MIN;
            p.ranges.max = RS_INPUT_GAIN_MAX;
            p.ranges.def = 0.0f;
            break;
        case RS_STEREO: knob(p, "Stereo", "stereo", 1.0f); break;
        case RS_VOLUME: knob(p, "Volume", "volume", 1.0f); break;
        case RS_STRUM_CV:      jack(p, "Strum", "strum_cv"); break;
        case RS_VOCT_CV:       jack(p, "V/Oct CV", "voct_cv"); break;
        case RS_FREQUENCY_CV:  jack(p, "FM CV", "fm_cv"); break;
        case RS_STRUCTURE_CV:  jack(p, "Structure CV", "structure_cv"); break;
        case RS_BRIGHTNESS_CV: jack(p, "Brightness CV", "brightness_cv"); break;
        case RS_DAMPING_CV:    jack(p, "Damping CV", "damping_cv"); break;
        case RS_POSITION_CV:   jack(p, "Position CV", "position_cv"); break;
        }
    }

    static void knob(Parameter& p, const char* name, const char* symbol, float def)
    {
        p.name = name;
        p.symbol = symbol;
        p.ranges.def = def;
    }

    static void jack(Parameter& p, const char* name, const char* symbol)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = "V";
        p.ranges.min = RS_CV_MIN;
        p.ranges.max = RS_CV_MAX;
        p.ranges.def = 0.0f;
    }

    float getParameterValue(uint32_t index) const override { return values[index]; }
    void setParameterValue(uint32_t index, float value) override
    {
        // A NaN would stick in the smoothing and the DSP: ignored.
        if (isfinite(value))
            values[index] = value;
    }

    void activate() override
    {
        const double host_rate = getSampleRate();
        const int host_block = (int)getBufferSize();
        const int max_host = host_block + 64;
        step = RS_RATE / host_rate;
        resample = fabs(host_rate - RS_RATE) > 0.5;
        const int max_mid = (int)(max_host * step) + 64;

        mb_arena_free(&io_arena);
        mb_arena_init(&io_arena, (16 << 20) + 16 * (max_host * 2 + max_mid + 8192) * sizeof(float));
        if (resample) {
            mb_resampler_init(&down, &io_arena, host_rate, RS_RATE, max_host);
            mb_resampler_init(&up, &io_arena, RS_RATE, host_rate, RS_BLOCK);
        }
        for (int c = 0; c < 2; ++c) {
            mid_tmp[c] = MB_ARENA_NEW(&io_arena, float, max_mid);
            in_tmp[c] = MB_ARENA_NEW(&io_arena, float, max_host);
        }
        mid_tmp_cap = max_mid;
        host_tmp_cap = (int)(RS_BLOCK / step) + 16;
        for (int c = 0; c < 2; ++c)
            host_tmp[c] = MB_ARENA_NEW(&io_arena, float, host_tmp_cap);
        const int in_cap = max_mid + 4096;
        in_fifo = { { MB_ARENA_NEW(&io_arena, float, in_cap), MB_ARENA_NEW(&io_arena, float, in_cap) },
                    0, in_cap };
        const int out_cap = max_host * 2 + 4096;
        out_fifo = { { MB_ARENA_NEW(&io_arena, float, out_cap), MB_ARENA_NEW(&io_arena, float, out_cap) },
                     0, out_cap };

        latency = (int)ceil(RS_BLOCK / step) + 2;
        if (resample)
            latency += (int)ceil(mb_resampler_latency(&down) / step)
                     + (int)ceil(mb_resampler_latency(&up));
        setLatency((uint32_t)latency);

        if (resample) {
            mb_resampler_reset(&down);
            mb_resampler_reset(&up);
        }
        in_fifo.len = 0;
        out_fifo.len = latency;
        for (int c = 0; c < 2; ++c)
            memset(out_fifo.ch[c], 0, sizeof(float) * latency);
        input_gain = powf(10.0f, values[RS_INPUT_GAIN] / 20.0f);
    }

    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midi, uint32_t midi_count) override
    {
        apply_settings();

        const float gain_target = powf(10.0f, values[RS_INPUT_GAIN] / 20.0f);
        const float gain_step = (gain_target - input_gain) / (float)(frames ? frames : 1);
        const uint32_t n_in = std::min(frames, (uint32_t)(getBufferSize() + 64));
        for (uint32_t i = 0; i < n_in; ++i) {
            input_gain += gain_step;
            // Cleaned: a NaN would stay in the DSP's filters for good.
            in_tmp[0][i] = in_tmp[1][i] = 0.5f * (mb_clean(inputs[0][i]) + mb_clean(inputs[1][i])) * input_gain;
        }
        input_gain = gain_target;

        // Bring in the input up to each MIDI event and render what it
        // allows, then apply the event: notes land on the next Rings
        // block (0.5 ms).
        uint32_t pos = 0;
        for (uint32_t e = 0; e <= midi_count; ++e) {
            const uint32_t at = e < midi_count ? std::min(std::max(midi[e].frame, pos), n_in) : n_in;
            if (at > pos) {
                const float* seg[2] = { in_tmp[0] + pos, in_tmp[1] + pos };
                if (resample) {
                    const int n = mb_resampler_process(&down, seg, (int)(at - pos), mid_tmp, mid_tmp_cap);
                    mb_fifo_push(&in_fifo, mid_tmp, n);
                } else {
                    float* s[2] = { (float*)seg[0], (float*)seg[1] };
                    mb_fifo_push(&in_fifo, s, (int)(at - pos));
                }
            }
            while (in_fifo.len >= RS_BLOCK) {
                render_block(in_fifo.ch[0]);
                mb_fifo_pop(&in_fifo, NULL, RS_BLOCK);
            }
            pos = at;
            if (e < midi_count)
                read_midi(&midi[e]);
        }

        const int have = std::min((int)frames, out_fifo.len);
        mb_fifo_pop(&out_fifo, outputs, have);
        for (int c = 0; c < 2; ++c)
            for (uint32_t i = have; i < frames; ++i)
                outputs[c][i] = 0.0f;
        // Never hand the host a NaN (mb_safe.h).
        for (int c = 0; c < 2; ++c)
            mb_clean_block(outputs[c], (int)frames);
    }

private:
    // -----------------------------------------------------------------------
    // Settings: the hardware's buttons, as Ui does.

    void apply_settings()
    {
        int poly = (int)values[RS_POLYPHONY];
        CONSTRAIN(poly, 1, 4);
        int model = (int)values[RS_MODEL];
        CONSTRAIN(model, 0, RS_MODEL_COUNT - 1);
        if (poly != part->polyphony()) {
            part->set_polyphony(poly);
            synth->set_polyphony(poly);
        }
        part->set_model((rings::ResonatorModel)model);
        synth->set_fx((rings::FxType)model);
    }

    // -----------------------------------------------------------------------
    // MIDI

    void read_midi(const MidiEvent* ev)
    {
        if (ev->size < 2)
            return;
        const uint8_t status = ev->data[0] & 0xF0;
        const uint8_t d1 = ev->data[1];
        const uint8_t d2 = ev->size > 2 ? ev->data[2] : 0;
        const bool pitch = values[RS_MIDI_PITCH] > 0.5f;
        const bool strum = values[RS_MIDI_STRUM] > 0.5f;
        // Both MIDI switches off: MIDI is ignored altogether.
        if (!pitch && !strum)
            return;
        if (status == 0x90 && d2 > 0) {
            if (strum) {
                // Queued: each strums (and sets the pitch, with MIDI
                // Pitch on) in turn.
                if (queue_len < RS_QUEUE)
                    queue[queue_len++] = d1;
            } else {
                // The note alone: Rings strums on a change of note when
                // nothing is patched into Strum.
                key = d1;
            }
        } else if (status == 0xE0 && pitch) {
            bend = (float)((d2 << 7 | d1) - 8192) / 8192.0f * RS_BEND_RANGE;
        } else if (status == 0xB0 && (d1 == 120 || d1 == 123)) {
            queue_len = 0;
        }
    }

    // -----------------------------------------------------------------------
    // Knobs and CVs, as cv_scaler.cc.

    // The low-passed channels: CVs, pots, attenuverters.
    enum {
        RS_LP_CV_FREQ, RS_LP_CV_STRUCTURE, RS_LP_CV_BRIGHTNESS, RS_LP_CV_DAMPING, RS_LP_CV_POSITION,
        RS_LP_POT_FREQ, RS_LP_POT_STRUCTURE, RS_LP_POT_BRIGHTNESS, RS_LP_POT_DAMPING, RS_LP_POT_POSITION,
        RS_LP_ATT_FREQ, RS_LP_ATT_STRUCTURE, RS_LP_ATT_BRIGHTNESS, RS_LP_ATT_DAMPING, RS_LP_ATT_POSITION,
        RS_LP_COUNT
    };

    float raw_value(int ch) const
    {
        static const int params[RS_LP_COUNT] = {
            RS_FREQUENCY_CV, RS_STRUCTURE_CV, RS_BRIGHTNESS_CV, RS_DAMPING_CV, RS_POSITION_CV,
            RS_FREQUENCY, RS_STRUCTURE, RS_BRIGHTNESS, RS_DAMPING, RS_POSITION,
            RS_FREQUENCY_AMT, RS_STRUCTURE_AMT, RS_BRIGHTNESS_AMT, RS_DAMPING_AMT, RS_POSITION_AMT,
        };
        const float v = values[params[ch]];
        if (ch <= RS_LP_CV_POSITION)
            return v * RS_CV_UNIT;
        if (ch <= RS_LP_POT_POSITION)
            return v;
        const float x = v - 0.5f;
        if (ch == RS_LP_ATT_FREQ) {
            const float x2 = x * x * 4.0f;
            const float x4 = x2 * x2 * 3.3f;
            return x < 0.0f ? -x4 : x4;
        }
        const float x2 = x * x * 4.0f * 3.3f;
        return x < 0.0f ? -x2 : x2;
    }

    static float lp_coefficient(int ch)
    {
        static const float c[RS_LP_COUNT] = {
            1.0f, 0.1f, 0.1f, 0.05f, 0.01f,
            0.01f, 0.01f, 0.01f, 0.01f, 0.01f,
            0.005f, 0.005f, 0.005f, 0.005f, 0.005f,
        };
        return c[ch];
    }

    float attenuvert(int cv, int pot, int att, float max) const
    {
        float v = lp[cv] * lp[att] + lp[pot];
        CONSTRAIN(v, 0.0f, max);
        return v;
    }

    void read_controls(rings::Patch* patch, rings::PerformanceState* ps)
    {
        for (int i = 0; i < RS_LP_COUNT; ++i)
            lp[i] += lp_coefficient(i) * (raw_value(i) - lp[i]);

        patch->structure = attenuvert(RS_LP_CV_STRUCTURE, RS_LP_POT_STRUCTURE, RS_LP_ATT_STRUCTURE, 0.9995f);
        patch->brightness = attenuvert(RS_LP_CV_BRIGHTNESS, RS_LP_POT_BRIGHTNESS, RS_LP_ATT_BRIGHTNESS, 1.0f);
        patch->damping = attenuvert(RS_LP_CV_DAMPING, RS_LP_POT_DAMPING, RS_LP_ATT_DAMPING, 1.0f);
        patch->position = attenuvert(RS_LP_CV_POSITION, RS_LP_POT_POSITION, RS_LP_ATT_POSITION, 1.0f);

        const float fm = lp[RS_LP_CV_FREQ] * 48.0f;
        const float error = fm - fm_cv;
        if (fabsf(error) >= 0.8f)
            fm_cv = fm;
        else
            fm_cv += 0.02f * error;
        ps->fm = fm_cv * lp[RS_LP_ATT_FREQ];
        CONSTRAIN(ps->fm, -48.0f, 48.0f);

        // Frequency: semitone steps with hysteresis (V/Oct counts as
        // patched: MIDI sets the note). Noon is the note itself.
        const float transpose = 60.0f * lp[RS_LP_POT_FREQ];
        const float hysteresis = transpose - transpose_q > 0.0f ? -0.3f : 0.3f;
        transpose_q = (float)(int)(transpose + hysteresis + 0.5f);
        ps->tonic = 12.0f + transpose_q;
        ps->note = values[RS_VOCT_CV] * 12.0f + (float)key + bend - 42.0f;
        // Keep the pitch (tonic + note + FM) within C-1..C9: Rings looks
        // it up in a table of +-128 semitones around A4 without a bounds
        // check, and the jacks, MIDI and FM together can go past it
        // (clap-validator's parameter bounds test hung on Windows).
        const float base = ps->tonic + ps->fm;
        CONSTRAIN(ps->note, 0.0f - base, 120.0f - base);

        // The chord, with its own hysteresis, read without the CV's
        // low-pass (cv_scaler.cc).
        float chord = values[RS_STRUCTURE_CV] * RS_CV_UNIT * lp[RS_LP_ATT_STRUCTURE] + lp[RS_LP_POT_STRUCTURE];
        chord *= (float)(rings::kNumChords - 1);
        const float ch_h = chord - (float)chord_q > 0.0f ? -0.1f : 0.1f;
        chord_q = (int)(chord + ch_h + 0.5f);
        CONSTRAIN(chord_q, 0, rings::kNumChords - 1);
        ps->chord = chord_q;
    }

    // -----------------------------------------------------------------------
    // One Rings block.

    void render_block(const float* in_raw)
    {
        rings::Patch patch;
        rings::PerformanceState ps;
        ps.strum = false;

        // Each MIDI switch on its own. Pitch off: as if no note had
        // come (V/Oct alone sets the pitch); Strum off: no MIDI strums.
        const bool midi_pitch = values[RS_MIDI_PITCH] > 0.5f;
        const bool midi_strum_on = values[RS_MIDI_STRUM] > 0.5f;
        if (!midi_pitch) {
            key = 60;
            bend = 0.0f;
        }
        if (!midi_strum_on)
            queue_len = 0;

        // MIDI strums, spaced by the strummer's inhibit time.
        ++blocks_since_strum;
        bool midi_strum = false;
        if (queue_len > 0 && blocks_since_strum >= RS_STRUM_GAP_BLOCKS) {
            if (midi_pitch)
                key = queue[0];
            for (int i = 1; i < queue_len; ++i)
                queue[i - 1] = queue[i];
            --queue_len;
            midi_strum = true;
            blocks_since_strum = 0;
        }
        read_controls(&patch, &ps);

        // The noise gate (rings.cc) and the Auto input's level detector.
        float in[RS_BLOCK];
        bool signal = false;
        for (int i = 0; i < RS_BLOCK; ++i) {
            const float s = in_raw[i];
            const float error = s * s - in_level;
            in_level += error * (error > 0.0f ? 0.1f : 0.0001f);
            in[i] = s * (in_level <= RS_NOISE_GATE ? in_level / RS_NOISE_GATE : 1.0f);
            signal = signal || in_level > RS_NOISE_GATE;
        }
        auto_hold = signal ? RS_AUTO_HOLD_BLOCKS : (auto_hold > 0 ? auto_hold - 1 : 0);
        const int mode = (int)values[RS_INPUT_MODE];
        const bool patched = mode == RS_INPUT_PATCHED || (mode == RS_INPUT_AUTO && auto_hold > 0);
        shared.input_patched.store(patched, std::memory_order_relaxed);
        if (!patched)
            for (int i = 0; i < RS_BLOCK; ++i)
                in[i] = 0.0f;

        // Strum: the jack's rising edges and MIDI. Unpatched (and MIDI
        // Strum off), the strummer finds its own strums.
        const float strum_v = values[RS_STRUM_CV];
        const bool jack_high = strum_v > RS_GATE_THRESHOLD
            || (strum_gate && strum_v > RS_GATE_THRESHOLD / 3.0f);
        const bool jack_edge = jack_high && !strum_gate;
        strum_gate = jack_high;
        ps.internal_strum = strum_v == 0.0f && !midi_strum_on;
        ps.internal_exciter = !patched;
        // MIDI Pitch on, V/Oct counts as patched (a new note strums); off,
        // as the module with V/Oct unplugged (input onsets strum).
        ps.internal_note = !midi_pitch && values[RS_VOCT_CV] == 0.0f;
        ps.strum = jack_edge || midi_strum;

        float out[RS_BLOCK], aux[RS_BLOCK];
        if (values[RS_STRING_SYNTH] > 0.5f) {
            // rings.cc: the easter egg takes the raw input.
            strummer->Process(NULL, RS_BLOCK, &ps);
            synth->Process(ps, patch, in_raw, out, aux, RS_BLOCK);
        } else {
            strummer->Process(in, RS_BLOCK, &ps);
            part->Process(ps, patch, in, out, aux, RS_BLOCK);
        }
        if (ps.strum)
            shared.strums.fetch_add(1, std::memory_order_relaxed);

        // Output section: ODD and EVEN, from both on each channel (the
        // hardware's ODD jack alone carries both) to left ODD, right
        // EVEN. Volume is an attenuator with an audio taper.
        const float spread = 1.0f - values[RS_STEREO];
        const float gain = values[RS_VOLUME] * values[RS_VOLUME];
        float l[RS_BLOCK], r[RS_BLOCK];
        for (int i = 0; i < RS_BLOCK; ++i) {
            const float g = out_gain + (gain - out_gain) * (float)(i + 1) / (float)RS_BLOCK;
            // rings.cc: the codec clips at full scale.
            const float o = std::max(-1.0f, std::min(1.0f, out[i]));
            const float a = std::max(-1.0f, std::min(1.0f, aux[i]));
            l[i] = (o + a * spread) * g;
            r[i] = (a + o * spread) * g;
        }
        out_gain = gain;

        float* blk[2] = { l, r };
        float** dst = blk;
        int n = RS_BLOCK;
        if (resample) {
            n = mb_resampler_process(&up, (const float* const*)blk, RS_BLOCK, host_tmp, host_tmp_cap);
            dst = host_tmp;
        }
        // ODD and EVEN summed can pass full scale: clip what the host
        // gets, as a safety.
        // Decaying resonators reach subnormal numbers: flush them, as
        // the hardware's 16-bit DAC would.
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) {
                CONSTRAIN(dst[c][i], -1.0f, 1.0f);
                if (fabsf(dst[c][i]) < 1e-20f)
                    dst[c][i] = 0.0f;
            }
        mb_fifo_push(&out_fifo, dst, n);
    }

    float values[RS_PARAM_COUNT];
    float lp[RS_LP_COUNT];
    float transpose_q = 30.0f;
    int chord_q = 0;
    float fm_cv = 0.0f;
    float in_level = 0.0f;
    int auto_hold = 0;
    bool strum_gate = false;
    int key = 60;
    float bend = 0.0f;
    int queue[RS_QUEUE];
    int queue_len = 0;
    int blocks_since_strum = 1000;
    float out_gain = 1.0f;
    float input_gain = 1.0f;

    rings::Part* part;
    rings::StringSynthPart* synth;
    rings::Strummer* strummer;
    mb_arena dsp_arena;

    mb_arena io_arena;
    bool resample = true;
    mb_resampler down;
    mb_resampler up;
    float* in_tmp[2];
    float* mid_tmp[2];
    int mid_tmp_cap = 0;
    float* host_tmp[2];
    int host_tmp_cap = 0;
    mb_fifo in_fifo;
    mb_fifo out_fifo;
    double step = 1.0;
    int latency = 0;

public:
    rs_shared shared;

private:
    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Resonator)
};

Plugin* createPlugin() { return new Resonator(); }

END_NAMESPACE_DISTRHO

rs_shared* rs_shared_of(void* plugin)
{
    return plugin ? &static_cast<DISTRHO::Resonator*>((DISTRHO::Plugin*)plugin)->shared : nullptr;
}
