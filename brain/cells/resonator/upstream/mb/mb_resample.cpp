#include "mb_resample.h"

#include <math.h>

static double mb_bessel_i0(double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 32; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

bool mb_resampler_init(mb_resampler* r, mb_arena* arena,
                       double in_rate, double out_rate, int max_in)
{
    r->step = in_rate / out_rate;
    r->half = 24;
    r->phases = 256;

    // Cutoff (in cycles per input sample) below the lower Nyquist, leaving
    // room for the transition band.
    double ratio = out_rate < in_rate ? out_rate / in_rate : 1.0;
    double fc = 0.5 * ratio * 0.91;
    // Widen the kernel when downsampling so the filter keeps its shape.
    if (ratio < 1.0)
        r->half = (int)ceil(r->half / ratio);

    const int taps = 2 * r->half;
    const double beta = 8.0;
    r->table = MB_ARENA_NEW(arena, float, (r->phases + 1) * taps);
    if (!r->table)
        return false;

    for (int p = 0; p <= r->phases; ++p) {
        double frac = (double)p / r->phases;
        float* row = r->table + p * taps;
        double sum = 0.0;
        for (int t = 0; t < taps; ++t) {
            // Tap t multiplies input sample (i - half + 1 + t), where i is
            // the integer part of the read position and frac its fraction.
            double x = (t - r->half + 1) - frac;
            double s = x == 0.0 ? 1.0 : sin(2.0 * M_PI * fc * x) / (M_PI * x);
            if (x == 0.0)
                s = 2.0 * fc;
            double w = x / r->half;
            double win = fabs(w) >= 1.0
                ? 0.0
                : mb_bessel_i0(beta * sqrt(1.0 - w * w)) / mb_bessel_i0(beta);
            row[t] = (float)(s * win);
            sum += s * win;
        }
        // Unity gain at DC for every phase.
        for (int t = 0; t < taps; ++t)
            row[t] = (float)(row[t] / sum);
    }

    r->hist_cap = max_in + taps + 8;
    r->hist[0] = MB_ARENA_NEW(arena, float, r->hist_cap);
    r->hist[1] = MB_ARENA_NEW(arena, float, r->hist_cap);
    if (!r->hist[0] || !r->hist[1])
        return false;
    mb_resampler_reset(r);
    return true;
}

void mb_resampler_reset(mb_resampler* r)
{
    // Start with a kernel's worth of silence so the first outputs are valid.
    r->hist_len = 2 * r->half;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < r->hist_len; ++i)
            r->hist[c][i] = 0.0f;
    r->pos = r->half - 1;
}

int mb_resampler_process(mb_resampler* r, const float* const in[2], int n_in,
                         float* const out[2], int max_out)
{
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n_in; ++i)
            r->hist[c][r->hist_len + i] = in[c][i];
    r->hist_len += n_in;

    const int taps = 2 * r->half;
    int n_out = 0;
    while (n_out < max_out) {
        int i = (int)r->pos;
        int first = i - r->half + 1;
        if (first + taps > r->hist_len)
            break;
        double frac = (r->pos - i) * r->phases;
        int p = (int)frac;
        float f = (float)(frac - p);
        const float* a = r->table + p * taps;
        const float* b = a + taps;
        for (int c = 0; c < 2; ++c) {
            const float* x = r->hist[c] + first;
            float sa = 0.0f, sb = 0.0f;
            for (int t = 0; t < taps; ++t) {
                sa += a[t] * x[t];
                sb += b[t] * x[t];
            }
            out[c][n_out] = sa + (sb - sa) * f;
        }
        ++n_out;
        r->pos += r->step;
    }

    // Drop input no future output can reach.
    int drop = (int)r->pos - r->half + 1;
    if (drop > 0) {
        for (int c = 0; c < 2; ++c)
            for (int i = drop; i < r->hist_len; ++i)
                r->hist[c][i - drop] = r->hist[c][i];
        r->hist_len -= drop;
        r->pos -= drop;
    }
    return n_out;
}

double mb_resampler_latency(const mb_resampler* r)
{
    return r->half / r->step;
}
