// Streaming stereo sample-rate converter (windowed sinc, polyphase table).
//
// Mutable modules run at their own fixed rates (Beads: 24, 32 or 48 kHz).
// The plugin converts the host's audio to that rate and back. Tables are
// built in mb_resampler_init (not real-time safe); mb_resampler_process is.

#pragma once

#include "mb_arena.h"

struct mb_resampler {
    double step;        // input samples per output sample
    double pos;         // next output position, in input samples from hist[0]
    int half;           // taps on each side of the centre
    int phases;         // table rows per input sample
    float* table;       // (phases + 1) rows of 2 * half taps
    float* hist[2];     // recent input, per channel
    int hist_len;
    int hist_cap;
};

// max_in: the most input frames one mb_resampler_process call will pass.
bool mb_resampler_init(mb_resampler* r, mb_arena* arena,
                       double in_rate, double out_rate, int max_in);

// Forget all input; output restarts in silence.
void mb_resampler_reset(mb_resampler* r);

// Consumes all n_in frames and writes every output frame they make
// possible, at most max_out (size it to n_in / step + 2). Returns the
// number written.
int mb_resampler_process(mb_resampler* r, const float* const in[2], int n_in,
                         float* const out[2], int max_out);

// Delay through the converter, in output frames.
double mb_resampler_latency(const mb_resampler* r);
