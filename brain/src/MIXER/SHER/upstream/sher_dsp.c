/* SHER sound core. Signal flow and every constant follow measurements of vørm fb01 0.29.3
 * (sher_tables.h = filter/stage fits, sher_fit.h = modulation/extras fits; data/MEASUREMENTS.md lists them).
 *
 * wet path:  [pre-EQ] -> TRIM -> [HI BOOST/CUT] -> + LFO bleed -> INPUT gain -> + noise/hum/FM bleed
 *            -> oversampled: asymmetric input stage -> F1 (TPT SVF, level-dependent damping) -> L/B/H + correction
 *            -> Out1 pole -> [Out1 asymmetry] ............................................... Out1
 *            -> PAR/SER feed -> F2 -> pole -> + Out1->Main -> Main valve stage -> DC block -> AM ... Main
 *            -> AR VCA -> WET level -> BYP/EFF (dry taken before TRIM) -> OUTPUT -> SAFETY -> WIDTH
 * modulation (octaves on the cutoffs): LFO (triangle / tempo-synced, ADSR->speed/depth), ADSR or follower x ENV,
 *            FM (audio-rate, internal / sidechain), TRACK (pitch follower), + OCTAVE / + QUINT. */
#include <math.h>
#include <string.h>
#include "sher_dsp.h"
#include "sher_tables.h"
#include "sher_fit.h"
/* tanh as a clamped continued fraction (error < 2e-4 below |x| 4.97, where it meets 1): libm's tanhf costs several
 * times more and the core calls it five times per oversampled step */
static inline float fast_tanh(float x) {
    if (x > 4.97f) return 1.f; if (x < -4.97f) return -1.f;
    float x2 = x * x;
    return x * (135135.f + x2 * (17325.f + x2 * (378.f + x2))) / (135135.f + x2 * (62370.f + x2 * (3150.f + 28.f * x2)));
}
#define tanhf fast_tanh

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static float interp(const float *xs, const float *ys, int n, float x) {
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < n; i++)
        if (x <= xs[i]) { float t = (x - xs[i - 1]) / (xs[i] - xs[i - 1]); return ys[i - 1] + t * (ys[i] - ys[i - 1]); }
    return ys[n - 1];
}
static float interp_log(const float *xs, const float *ys, int n, float x) {   /* times/rates: log-linear */
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < n; i++)
        if (x <= xs[i]) { float t = (x - xs[i - 1]) / (xs[i] - xs[i - 1]); return expf(logf(ys[i - 1]) * (1 - t) + logf(ys[i]) * t); }
    return ys[n - 1];
}
#define NE(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ---- biquads ---- */
static inline float bq(bq_t *f, float x) {
    float y = f->b[0] * x + f->z[0]; f->z[0] = f->b[1] * x - f->b[3] * y + f->z[1]; f->z[1] = f->b[2] * x - f->b[4] * y; return y;
}
static void bq_set(bq_t *f, double b0, double b1, double b2, double a0, double a1, double a2) {
    f->b[0] = (float)(b0 / a0); f->b[1] = (float)(b1 / a0); f->b[2] = (float)(b2 / a0); f->b[3] = (float)(a1 / a0); f->b[4] = (float)(a2 / a0);
}
static void bq_lp(bq_t *f, double fs, double fc, double q) {
    double w = 2 * M_PI * fc / fs, c = cos(w), al = sin(w) / (2 * q);
    bq_set(f, (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}
static void bq_hp(bq_t *f, double fs, double fc, double q) {
    double w = 2 * M_PI * fc / fs, c = cos(w), al = sin(w) / (2 * q);
    bq_set(f, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
static void bq_shelf(bq_t *f, double fs, double fc, double db, int high, double s) {   /* RBJ shelves, slope s */
    double A = pow(10, db / 40), w = 2 * M_PI * fc / fs, c = cos(w), sn = sin(w);
    double al = sn / 2 * sqrt((A + 1 / A) * (1 / s - 1) + 2), sq = 2 * sqrt(A) * al;
    if (high) bq_set(f, A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                     (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    else bq_set(f, A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}
static void bq_peak(bq_t *f, double fs, double fc, double db, double q) {
    double A = pow(10, db / 40), w = 2 * M_PI * fc / fs, c = cos(w), al = sin(w) / (2 * q);
    bq_set(f, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}

/* ---- filter tables ([cut 1..10][res 1..7], log-interpolated in cut for f0/g/fp) ---- */
typedef struct { float f0, k, g, kb, kh, fp; } fpar;
static float tab(const float *t, int ci, int ri) { return t[ci * 7 + ri]; }
static void filter_params(float cut, float res, fpar *o, int f2) {
    float c = clampf(cut, 1.f, 10.f) - 1.f; int ci = (int)c; if (ci > 8) ci = 8; float cf = c - ci;
    float r = clampf(res, 1.f, 10.f), rr = (r > 7.f ? 7.f : r) - 1.f; int ri = (int)rr; if (ri > 5) ri = 5; float rf = rr - ri;
#define CI(T, R, LOG) (LOG ? expf(logf(tab(T, ci, R)) * (1 - cf) + logf(tab(T, ci + 1, R)) * cf) : tab(T, ci, R) * (1 - cf) + tab(T, ci + 1, R) * cf)
    o->f0 = CI(F1_F0, ri, 1) * (1 - rf) + CI(F1_F0, ri + 1, 1) * rf;
    o->g = CI(F1_G, ri, 1) * (1 - rf) + CI(F1_G, ri + 1, 1) * rf;
    o->fp = CI(F1_FP, ri, 1) * (1 - rf) + CI(F1_FP, ri + 1, 1) * rf;
    o->kb = CI(F1_KB, ri, 0) * (1 - rf) + CI(F1_KB, ri + 1, 0) * rf;
    o->kh = CI(F1_KH, ri, 0) * (1 - rf) + CI(F1_KH, ri + 1, 0) * rf;
    float iq0 = 1.f / CI(F1_Q, ri, 0), iq1 = 1.f / CI(F1_Q, ri + 1, 0);
    o->k = iq0 * (1 - rf) + iq1 * rf;
    if (r > 7.f) { float d7 = 1.f / CI(F1_Q, 6, 0), xs[4] = {7, 8, 9, 10}, ys[4] = {d7, RES_D8, RES_D9, RES_D10};
                   if (f2) { ys[1] = F2_D8; ys[2] = F2_D9; ys[3] = F2_D10; } o->k = interp(xs, ys, 4, r);
                   if (f2) o->f0 *= interp(xs, (float[4]){1, F2_F0M8, F2_F0M9, F2_F0M10}, 4, r); }
    if (f2) {   /* vørm's F2 tuning/level differ from F1's at the same settings: measured grid, res 4..8 (8 = 9 = 10), cut 1..10 */
        float rq = clampf(r, 4.f, 8.f) - 4.f; int r0 = (int)rq; if (r0 > 3) r0 = 3; float rw = rq - r0;
        float c0 = logf(F2_F0C[r0 * 10 + ci]) * (1 - cf) + logf(F2_F0C[r0 * 10 + ci + 1]) * cf;
        float c1 = logf(F2_F0C[(r0 + 1) * 10 + ci]) * (1 - cf) + logf(F2_F0C[(r0 + 1) * 10 + ci + 1]) * cf;
        o->f0 *= expf(c0 * (1 - rw) + c1 * rw);
        float l0 = F2_GC_DB[r0 * 10 + ci] * (1 - cf) + F2_GC_DB[r0 * 10 + ci + 1] * cf;
        float l1 = F2_GC_DB[(r0 + 1) * 10 + ci] * (1 - cf) + F2_GC_DB[(r0 + 1) * 10 + ci + 1] * cf;
        o->g *= powf(10.f, (l0 * (1 - rw) + l1 * rw) / 20.f);
    }
#undef CI
}
static void mix_weights(float lbh, float bb, float *wl, float *wb, float *wh) {
    lbh = clampf(lbh, 0, 10); bb = clampf(bb, 0, 10);
    if (lbh <= 5) { *wl = 1 - lbh / 5; *wb = lbh / 5; *wh = 0; } else { *wl = 0; *wb = 1 - (lbh - 5) / 5; *wh = (lbh - 5) / 5; }
    if (bb > 5) { float c = (bb - 5) / 5; *wl += c; *wb -= c; *wh += c; } else *wb -= (5 - bb) / 5;
}
/* one oversampled TPT SVF step; damping falls with level: k = d0 - r*S(bp) */
static inline float svf(float *ic1, float *ic2, float *bp, float x, float g, float kmin, float a_sat,
                        float kb, float kh, float wl, float wb, float wh, float leak) {
    float av = a_sat * *bp, S = fabsf(av) < 1e-6f ? 1.f : tanhf(av) / av;
    float k = RES_D0 - (RES_D0 - kmin) * S;
    float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    float v3 = x - *ic2, v1 = a1 * *ic1 + a2 * v3, v2 = *ic2 + a2 * *ic1 + a3 * v3;
    *ic1 = 2 * v1 - *ic1; *ic2 = 2 * v2 - *ic2;
    float hp = x - k * v1 - v2; *bp = v1;
    return (wl - leak) * v2 + wb * kb * v1 + wh * kh * hp;
}

static void build_os(sher_core *c, int os) {
    c->os = os; c->os_bq = os;
    double fs2 = c->fs * os;
    for (int ch = 0; ch < 2; ch++) {
        sher_path *p = &c->p[ch];
        bq_lp(&p->up[0], fs2, 0.45 * c->fs, 0.5412); bq_lp(&p->up[1], fs2, 0.45 * c->fs, 1.3066);
        p->dn1[0] = p->dn2[0] = p->up[0]; p->dn1[1] = p->dn2[1] = p->up[1];
        for (int k = 0; k < 2; k++) { p->up[k].z[0] = p->up[k].z[1] = 0; p->dn1[k].z[0] = p->dn1[k].z[1] = 0; p->dn2[k].z[0] = p->dn2[k].z[1] = 0; }
    }
}

void sher_init(sher_core *c, float fs) {
    memset(c, 0, sizeof *c);
    c->fs = fs; c->bpm = 120;
    build_os(c, 8);
    for (int ch = 0; ch < 2; ch++) {
        sher_path *p = &c->p[ch];
        bq_hp(&p->bleed_hp[0], fs, 40, 0.5412); bq_hp(&p->bleed_hp[1], fs, 40, 1.3066);
        bq_set(&p->eq_lo, 1, 0, 0, 1, 0, 0); p->eq_mid = p->eq_mid2 = p->eq_hi = p->hi_sw = p->eq_lo; p->eq_mid_g = 1;
        p->rng = 0x9E3779B9u * (ch + 1);
    }
    c->lim_env[0] = c->lim_env[1] = 1; c->ar_u = -1;
    c->trk_hz = 220; c->trk_period = fs / 220; c->sm_byp = 1; c->sm_wet = 1; c->sm_out = 1;
}

/* ---- MIDI trigger notes, channel 16 (vørm Quick Guide table = Sherman manual) ---- */
void sher_midi(sher_core *c, const uint8_t *m, int len) {
    if (len < 3 || (m[0] & 0x0F) != 15) return;
    int st = m[0] & 0xF0, note = m[1], on = st == 0x90 && m[2] > 0, off = st == 0x80 || (st == 0x90 && m[2] == 0);
    if (on) switch (note) {
        case 72: c->block_adsr = 0; break;  case 73: c->block_adsr = 1; break;
        case 74: c->block_ar = 0; break;    case 75: c->block_ar = 1; break;
        case 77: c->midi_adsr = 1; c->fast_a_adsr = 1; c->adsr_st = 1; break;
        case 78: c->midi_adsr = 1; c->fast_a_adsr = 0; c->adsr_st = 1; break;
        case 79: c->midi_adsr = 0; c->gate_adsr_audio = 0; c->fast_r_adsr = 1; c->adsr_st = 3; break;
        case 80: c->midi_adsr = c->midi_ar = 1; c->fast_a_adsr = c->fast_a_ar = 0; c->adsr_st = c->ar_st = 1; break;
        case 81: c->midi_ar = 1; c->fast_a_ar = 1; c->ar_st = 1; break;
        case 82: c->midi_ar = 1; c->fast_a_ar = 0; c->ar_st = 1; break;
        case 83: c->midi_ar = 0; c->gate_ar_audio = 0; c->fast_r_ar = 1; c->ar_st = 3; break;
    }
    if (off) switch (note) {
        case 77: case 78: c->midi_adsr = 0; break;
        case 80: c->midi_adsr = c->midi_ar = 0; break;
        case 81: case 82: c->midi_ar = 0; break;
    }
}

/* ---- per-block settings ---- */
typedef struct {
    float gin, trim, wet, out, dry, byp_w, byp_d;
    fpar a, b; float g2, leak2, wl1, wb1, wh1, wl2, wb2, wh2, pser, o1m;
    float lfo_hz, lfo_oct, env1, env2, fm_oct, fm_sc_g, am_k, am_k2, am_sc_g;
    float att, dec, rel, sus, ar_t50a, ar_t50r;
    float fol_k, fol_a, fol_r, fol_focus;
    float noise_g, hum_g, fmbleed_g, lbleed_g, asym, asym_k, thr, a2spd, a2dep;
    float ceil_lin; int os;
    float dc_c, sc_c, p1c, p2c;
} blk_t;

static float adsr_time(const float *tab_, float knob, int rng, const float *rng_mul, int cont) {
    float t = interp_log(ADSR_KNOB10, tab_, 9, knob);
    if (!cont) t *= rng_mul[rng];
    return t;
}

static void block_setup(sher_core *c, const sher_params *p, blk_t *b) {
    int os = p->eco == 0 || p->quality == 0 ? 2 : (p->quality == 1 ? 4 : 8);
    if (os != c->os) build_os(c, os);
    b->os = os;
    float fs2 = c->fs * os;
    const voicing_t *v = &VOICING[p->voicing < 0 || p->voicing > 5 ? 0 : p->voicing];
    b->gin = powf(10.f, (interp(IN_KNOB, IN_DB, 12, p->input) + v->in_db) / 20.f);
    b->trim = powf(10.f, (p->trim - TRIM_REF_DB) / 20.f);
    filter_params(p->f1_freq, p->f1_reso, &b->a, 0);
    filter_params(p->f2_freq, p->f2_reso, &b->b, 1);
    b->a.f0 *= v->f0_mul; b->b.f0 *= v->f0_mul;
    int ci = (int)clampf(roundf(p->f2_freq), 1, 10) - 1, ri = (int)clampf(roundf(p->f2_reso), 1, 7) - 1;
    b->g2 = powf(10.f, F2_GAIN_DB[ci * 7 + ri] / 20.f); b->leak2 = powf(10.f, F2_LEAK_DB[ci * 7 + ri] / 20.f);
    mix_weights(p->f1_lbh, p->f1_corr, &b->wl1, &b->wb1, &b->wh1);
    mix_weights(p->f2_lbh, p->f2_corr, &b->wl2, &b->wb2, &b->wh2);
    b->pser = clampf(p->par_ser / 10.f, 0, 1); b->o1m = clampf(p->out1_main, 0, 1);
    /* LFO */
    b->lfo_hz = interp_log(LFO_KNOB, LFO_HZ, 14, p->lfo_speed) * v->lfo_mul;
    if (p->lfo_sync == 0 && p->lfo_speed < SYNC_AUDIO_KNOB) {      /* tempo divisions below the audio-rate range */
        int i = (int)clampf(floorf(p->lfo_speed / SYNC_AUDIO_KNOB * NE(SYNC_BEATS)), 0, NE(SYNC_BEATS) - 1);
        b->lfo_hz = (float)(c->bpm / 60.0 / SYNC_BEATS[i]);
    }
    b->lfo_oct = LFO_OCT_PER_UNIT * p->lfo_depth;
    b->a2spd = p->a2spd; b->a2dep = p->a2dep;
    b->env1 = ENV_OCT_FULL * p->f1_env * v->env_mul; b->env2 = ENV_OCT_FULL * p->f2_env * v->env_mul;
    /* FM: audio-rate cutoff modulation, octaves per unit of the stage input */
    b->fm_oct = interp(FM_KNOB, FM_OCT, NE(FM_KNOB), p->fm) * v->fm_mul;
    b->fm_sc_g = powf(10.f, p->fm_sc / 20.f);
    b->am_k = interp(AM_KNOB, AM_DEPTH, NE(AM_KNOB), p->am); b->am_k2 = interp(AM_KNOB, AM_MAIN_DEPTH, NE(AM_KNOB), p->am);
    b->am_sc_g = powf(10.f, p->am_sc / 20.f);
    /* ADSR: A linear to the peak, D/R exponential; S -5..5 */
    int cont = p->cont_t == 0; float fast = p->adsr_fast == 0 ? ADSR_FAST_MUL : 1.f;
    b->att = adsr_time(ADSR_ATT_S, p->adsr_a, p->a_rng, RNG_A, cont) * fast * v->adsr_mul;
    b->dec = adsr_time(ADSR_DEC_TAU, p->adsr_d, p->d_rng, RNG_D, cont) * fast * v->adsr_mul;
    b->rel = adsr_time(ADSR_REL_TAU, p->adsr_r, p->r_rng, RNG_R, cont) * fast * v->adsr_mul;
    b->sus = interp(SUS_KNOB, SUS_LVL, NE(SUS_KNOB), p->adsr_s);
    b->ar_t50a = interp_log(AR_KNOB10, AR_T50A, NE(AR_KNOB10), p->ar_a) * (p->ar_fast == 0 ? AR_FAST_MUL : 1.f);
    b->ar_t50r = interp_log(AR_KNOB10, AR_T50R, NE(AR_KNOB10), p->ar_r);
    /* follower */
    b->fol_k = FOL_K * powf(10.f, interp(FOL_SENS_KNOB, FOL_SENS_DB, NE(FOL_SENS_KNOB), p->fol_sens) / 20.f) * v->fol_mul;
    b->fol_a = 1.f - expf(-1.f / (interp_log(FOL_T_KNOB, FOL_ATT_S, NE(FOL_T_KNOB), p->fol_a) * c->fs));
    b->fol_r = 1.f - expf(-1.f / (interp_log(FOL_T_KNOB, FOL_REL_S, NE(FOL_T_KNOB), p->fol_r) * c->fs));
    b->fol_focus = p->fol_focus;
    /* character (presets set the four extras; CUSTOM uses the knobs) */
    float hum = p->hum, nz = p->noise, fmb = p->fm_bleed, asym = p->asym;
    if (p->character == 1) { hum = 5; nz = 5; fmb = 5; asym = 0; }
    else if (p->character == 2) { hum = 7; nz = 7; fmb = 6; asym = 0.3f; }
    else if (p->character == 0) { hum = 0; nz = 0; fmb = 0; asym = 0; }
    b->hum_g = hum <= 0 ? 0 : HUM_LIN_AT10 * powf(10.f, interp(XTRA_KNOB, HUM_DB, NE(XTRA_KNOB), hum) / 20.f);
    b->noise_g = nz <= 0 ? 0 : NOISE_LIN_AT10 * powf(10.f, interp(XTRA_KNOB, NOISE_DB, NE(XTRA_KNOB), nz) / 20.f);
    b->fmbleed_g = fmb <= 0 ? 0 : FMBLEED_LIN_AT10 * powf(10.f, interp(XTRA_KNOB, NOISE_DB, NE(XTRA_KNOB), fmb) / 20.f);
    b->lbleed_g = p->lfo_bleed <= 0 ? 0 : LBLEED_LIN_AT10 * powf(10.f, interp(XTRA_KNOB, BLEED_DB, NE(XTRA_KNOB), p->lfo_bleed) / 20.f);
    b->asym = asym;
    b->asym_k = asym > 0 ? ASYM_K * powf(asym, ASYM_EXP) : 0.f;
    /* trigger threshold; SENSITRIG doubles the sensitivity (Sherman manual) */
    b->thr = powf(10.f, (p->trig + TRIG_OFFSET_DB - (p->sens_lim == 0 ? 6.0206f : 0.f)) / 10.f);   /* power, RMS detector */
    /* levels */
    b->wet = powf(10.f, p->wet / 20.f); b->out = powf(10.f, p->output / 20.f);
    float m = clampf(p->byp_eff / 10.f, 0, 1);
    if (p->curve == 1) { b->byp_w = sinf(m * (float)M_PI / 2); b->byp_d = cosf(m * (float)M_PI / 2); } else { b->byp_w = m; b->byp_d = 1 - m; }
    b->ceil_lin = powf(10.f, p->ceiling / 20.f);
    /* pre-EQ and HI BOOST/CUT (per block: cheap, and only when changed would be nicer, but the knobs rarely move) */
    for (int ch = 0; ch < 2; ch++) {
        sher_path *pp = &c->p[ch];
        bq_t t;
        bq_shelf(&t, c->fs, clampf(p->eq_lof, 20, 1000), p->eq_low, 0, EQ_SHELF_S); memcpy(pp->eq_lo.b, t.b, sizeof t.b);
        { bq_t a, bb; double gm = pow(10, p->eq_mid / 20);           /* mid: gain between the shelves (measured shape) */
          bq_shelf(&a, c->fs, clampf(p->eq_lof, 20, 1000), -p->eq_mid, 0, EQ_SHELF_S);
          bq_shelf(&bb, c->fs, clampf(p->eq_hif, 1000, 16000), -p->eq_mid, 1, EQ_SHELF_S);
          memcpy(pp->eq_mid.b, a.b, sizeof a.b); memcpy(pp->eq_mid2.b, bb.b, sizeof bb.b); pp->eq_mid_g = (float)gm; }
        bq_shelf(&t, c->fs, clampf(p->eq_hif, 1000, 16000), p->eq_hi, 1, EQ_SHELF_S); memcpy(pp->eq_hi.b, t.b, sizeof t.b);
        bq_shelf(&t, c->fs, HI_SW_HZ, p->hi_eq == 0 ? HI_BOOST_DB : p->hi_eq == 2 ? -HI_BOOST_DB : 0.0, 1, 0.7); memcpy(pp->hi_sw.b, t.b, sizeof t.b);
    }
    b->dc_c = 1 - expf(-2 * (float)M_PI * 5.f / fs2); b->sc_c = 1 - expf(-2 * (float)M_PI * 10.f / fs2);
    b->p1c = 1 - expf(-2 * (float)M_PI * b->a.fp / fs2); b->p2c = 1 - expf(-2 * (float)M_PI * b->b.fp / fs2);
}

static inline float noise_u(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return (float)(int32_t)*s * (1.f / 2147483648.f); }

/* ---- the oversampled core for one path; returns Out1 and Main for one host sample ---- */
static inline void core_sample(sher_core *c, sher_path *P, const sher_params *p, const blk_t *b, float x, float fm_sig,
                               float fc1, float fc2, float lim, float *o1, float *om, float am_mod) {
    const int os = b->os; const float fs2 = c->fs * os;
    const float dc_c = b->dc_c, sc_c = b->sc_c, p1c = b->p1c, p2c = b->p2c;
    float out1 = 0, mainv = 0;
    /* audio-rate FM: the cutoffs follow the FM signal (held across the oversampled steps of this sample) */
    float fmx = fm_sig * b->fm_oct;
    float g1 = tanf((float)M_PI * clampf(fc1 * exp2f(fmx), 10.f, 0.45f * fs2) / fs2);
    float g2 = tanf((float)M_PI * clampf(fc2 * exp2f(fmx), 10.f, 0.45f * fs2) / fs2);
    for (int k = 0; k < os; k++) {
        float u = bq(&P->up[1], bq(&P->up[0], k == 0 ? x * os : 0.f));
        /* input stage: asymmetric tanh, its bias follows the output's DC */
        float vv = u + SAT_B - SAT_KFB * P->sat_dc, C = vv >= 0 ? SAT_CP : SAT_CN, C0 = SAT_B >= 0 ? SAT_CP : SAT_CN;
        float o = C * tanhf(vv / C) - C0 * tanhf(SAT_B / C0);
        P->sat_dc += dc_c * (o - P->sat_dc);
        float sat = SAT_OG * o * lim * (1.f + am_mod);
        float c1 = b->a.g * svf(&P->f1_ic1, &P->f1_ic2, &P->f1_bp, sat, g1, b->a.k, RES_ASAT, b->a.kb, b->a.kh, b->wl1, b->wb1, b->wh1, 0.f);
        P->f1_lp += p1c * (c1 - P->f1_lp);
        float ov = P->f1_lp / lim;
        if (b->asym > 0) {                       /* Out1 asymmetry: even harmonics only (measured), DC removed */
            float q = ov * ov, e = b->asym_k * q / (1.f + ASYM_Q * q); P->asym_dc += dc_c * (e - P->asym_dc); ov += e - P->asym_dc;
        }
        P->f1_sc += sc_c * (c1 - P->f1_sc);
        float f2in = (1 - b->pser) * sat + b->pser * SER_GAIN * (c1 - P->f1_sc);
        float c2 = b->b.g * svf(&P->f2_ic1, &P->f2_ic2, &P->f2_bp, f2in * b->g2, g2, b->b.k, RES_ASAT * F2_ASAT_SCALE, b->b.kb, b->b.kh, b->wl2, b->wb2, b->wh2, b->leak2);
        P->f2_lp += p2c * (c2 - P->f2_lp);
        float m = P->f2_lp / lim + b->o1m * O1M_GAIN * (1 - b->pser) * (P->f1_lp / lim);
        float vm = MAIN_G * m / 1.2135f;         /* stage fitted without F2's +1.68 dB */
        float mv = MAIN_GO * MAIN_C * (tanhf((vm + MAIN_B) / MAIN_C) - tanhf(MAIN_B / MAIN_C));
        P->main_dc += dc_c * (mv - P->main_dc); mv -= P->main_dc;
        out1 = bq(&P->dn1[1], bq(&P->dn1[0], ov));
        mainv = bq(&P->dn2[1], bq(&P->dn2[0], mv));
    }
    (void)p;
    *o1 = out1; *om = mainv * (1.f + b->am_k2 * P->am_lp);   /* Main gets a second AM at its output (measured: more 2nd harmonic on Main) */
}

static float safety(int mode, float x, float ceil_lin, float *env) {
    if (mode == 0) return x;
    if (mode == 3) return clampf(x, -ceil_lin, ceil_lin);
    if (mode == 2) {                             /* soft clip: linear below the knee, tanh above it, never past the ceiling */
        float a = fabsf(x), k = SOFT_KNEE * ceil_lin;
        if (a <= k) return x;
        float y = k + (ceil_lin - k) * tanhf((a - k) / (ceil_lin - k));
        return x < 0 ? -y : y;
    }
    /* limiter: instant attack, ~50 ms release on the shared gain */
    float a = fabsf(x), g = a > ceil_lin ? ceil_lin / a : 1.f;
    if (g < *env) *env = g; else *env += (1.f - *env) * (1.f - expf(-1.f / (LIM_REL_S * 44100.f)));
    return clampf(x * *env, -ceil_lin, ceil_lin);
}

void sher_process(sher_core *c, const sher_params *p, const float *inl, const float *inr, float *outl, float *outr, int n) {
#if defined(__arm__) && defined(__ARM_FP)
    {   /* flush denormals to zero for this block (VFP keeps them by default; feedback tails would crawl through them) */
        unsigned fpscr; __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr)); __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr | (1u << 24)));
    }
#elif defined(__aarch64__)
    {   /* same on 64-bit ARM (Gen2): FPCR.FZ, bit 24 */
        unsigned long fpcr; __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr)); __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (1ul << 24)));
    }
#endif
    blk_t b; block_setup(c, p, &b);
    const float fs = c->fs, dt = 1.f / fs;
    const int stereo = p->stereo_in == 0;
    fpar fa = b.a, fb = b.b;
    const float hum_w = 2 * (float)M_PI * HUM_HZ / fs;
    float *lim_env = c->lim_env;
    const float trig_c = 1 - expf(-dt / TRIG_TAU), fol_focus_c = 1 - expf(-2 * (float)M_PI * FOL_FOCUS_HZ / fs);
    const float fol_rms_c = 1 - expf(-dt / FOL_RMS_S);
    const float am_lp_c = 1 - expf(-2 * (float)M_PI * fminf(AM_LP_HZ, 0.45f * fs) / fs);
    float trk_lp_c = 1 - expf(-2 * (float)M_PI * 900.f / fs);
    for (int i = 0; i < n; i++) {
        float L = inl[i], R = inr[i];
        /* inputs: mono (L, R, L+R) or stereo; the other side is the sidechain (FM/AM/follower/trigger SC) */
        float m0, in1 = 0, sc;
        if (stereo) { m0 = L; in1 = R; sc = 0; }
        else if (p->mono_in == 1) { m0 = R; sc = L; } else if (p->mono_in == 2) { m0 = 0.5f * (L + R); sc = 0; } else { m0 = L; sc = R; }
        float fm_sc_sig = sc * b.fm_sc_g, am_sc_sig = sc * b.am_sc_g;   /* FM IN / AM IN buses share the one sidechain */
        (void)am_sc_sig;
        /* ---- triggers ---- */
        float s0 = m0 * b.trim * b.gin, trig_in = p->trig_src == 0 ? s0 : sc * b.trim * b.gin;   /* RMS after the input gain */
        c->trig_lvl += trig_c * (trig_in * trig_in - c->trig_lvl);
        c->trig_sc_lvl += trig_c * (s0 * s0 - c->trig_sc_lvl);                                          /* AR detects the main input */
        int ga = c->trig_lvl > b.thr, gr = c->trig_sc_lvl > b.thr;
        int gate_a_audio = p->audio_adsr == 0 && !c->block_adsr && ga, gate_r_audio = p->audio_ar == 0 && !c->block_ar && gr;
        int prev_a = c->gate_adsr_audio || c->midi_adsr, prev_r = c->gate_ar_audio || c->midi_ar;
        c->gate_adsr_audio = gate_a_audio; c->gate_ar_audio = gate_r_audio;
        int ga_all = gate_a_audio || c->midi_adsr, gr_all = gate_r_audio || c->midi_ar;
        if (ga_all && !prev_a) { c->adsr_st = 1; }
        if (!ga_all && prev_a && c->adsr_st != 0) c->adsr_st = 3;
        if (gr_all && !prev_r) { c->ar_st = 1; c->ar_u = -1; if (p->ar_trig == 1) c->lfo_ph = 0; }
        if (!gr_all && prev_r && c->ar_st != 0) { c->ar_st = 3; c->ar_u = -1; }
        /* ---- ADSR: attack linear to 1, decay exponential to S, release exponential to 0 ---- */
        float att = c->fast_a_adsr ? b.att * 0.25f : b.att, rel = c->fast_r_adsr ? b.rel * 0.25f : b.rel;
        if (c->adsr_st == 1) { c->adsr += dt / fmaxf(att, 1e-4f); if (c->adsr >= 1) { c->adsr = 1; c->adsr_st = 2; } }
        else if (c->adsr_st == 2) c->adsr += (b.sus - c->adsr) * (1 - expf(-dt / fmaxf(b.dec, 1e-4f)));
        else if (c->adsr_st == 3) { c->adsr += (0 - c->adsr) * (1 - expf(-dt / fmaxf(rel, 1e-4f))); if (fabsf(c->adsr) < 1e-5f) { c->adsr = 0; c->adsr_st = 0; c->fast_r_adsr = 0; } }
        /* ---- AR VCA ---- */
        /* measured curves: one shape each for attack and release, scaled in time by the knob (t50 = time to half) */
        float t50a = c->fast_a_ar ? b.ar_t50a * AR_FAST_MUL : b.ar_t50a, t50r = c->fast_r_ar ? b.ar_t50r * 0.25f : b.ar_t50r;
        if (p->ar_on != 0) c->ar = 1.f;
        else if (c->ar_st == 1) {
            if (c->ar_u < 0) c->ar_u = interp(AR_SHAPE_A_G, AR_SHAPE_A_U, NE(AR_SHAPE_A_G), c->ar);   /* continue from the present level */
            c->ar_u += dt / fmaxf(t50a, 1e-5f); c->ar = interp(AR_SHAPE_A_U, AR_SHAPE_A_G, NE(AR_SHAPE_A_U), c->ar_u);
            if (c->ar_u >= AR_SHAPE_A_U[NE(AR_SHAPE_A_U) - 1]) { c->ar = 1; c->ar_st = 2; }
        }
        else if (c->ar_st == 2) c->ar = 1.f;
        else if (c->ar_st == 3) {
            if (c->ar_u < 0) {             /* inverse of the falling release curve */
                float g[NE(AR_SHAPE_R_G)], u[NE(AR_SHAPE_R_U)];
                for (int q = 0; q < NE(g); q++) { g[q] = AR_SHAPE_R_G[NE(g) - 1 - q]; u[q] = AR_SHAPE_R_U[NE(g) - 1 - q]; }
                c->ar_u = interp(g, u, NE(g), c->ar);
            }
            c->ar_u += dt / fmaxf(t50r, 1e-5f); c->ar = interp(AR_SHAPE_R_U, AR_SHAPE_R_G, NE(AR_SHAPE_R_U), c->ar_u);
            if (c->ar_u >= AR_SHAPE_R_U[NE(AR_SHAPE_R_U) - 1]) { c->ar = 0; c->ar_st = 0; c->fast_r_ar = 0; }
        }
        else c->ar = 0.f;
        /* ---- envelope follower (per path; shared for the modulation as vørm links stereo) ---- */
        float fol_src = (p->fol_src == 0 ? m0 : sc) * b.trim;
        sher_path *P0 = &c->p[0];
        P0->fol_lo += fol_focus_c * (fol_src - P0->fol_lo);
        float lo = P0->fol_lo, hi = fol_src - lo, ff = b.fol_focus;
        float det = ff >= 0 ? (1 - ff) * fol_src + ff * FOL_FOCUS_HP_G * hi : (1 + ff) * fol_src - ff * FOL_FOCUS_LP_G * lo;
        P0->fol_hi += fol_rms_c * (det * det - P0->fol_hi);                    /* short RMS */
        float rms = sqrtf(P0->fol_hi);
        float fa_c = rms > P0->fol_env ? b.fol_a : b.fol_r; P0->fol_env += fa_c * (rms - P0->fol_env);
        float fol = fminf(FOL_MAX_OCT, b.fol_k * P0->fol_env) / ENV_OCT_FULL;  /* in envelope units (1 = full ADSR) */
        float env = p->mod_src == 1 ? fol : c->adsr;
        /* ---- LFO (triangle), ADSR -> speed/depth; LFO bleed into the input ---- */
        float a_env = p->mod_src == 1 ? 0 : c->adsr;
        double hz = b.lfo_hz * exp2f(b.a2spd * a_env * A2SPD_OCT);
        c->lfo_ph += hz * dt; c->lfo_ph -= floor(c->lfo_ph);
        float tri = 4.f * fabsf((float)c->lfo_ph - 0.5f) - 1.f;
        float lfo_oct = (b.lfo_oct + LFO_OCT_PER_UNIT * b.a2dep * a_env * A2DEP_UNITS) * tri;
        /* ---- pitch tracker (TRACK, dividers) on the mono input ---- */
        c->trk_lp1 += trk_lp_c * (m0 - c->trk_lp1); c->trk_lp2 += trk_lp_c * (c->trk_lp1 - c->trk_lp2);
        float tv = c->trk_lp2; c->trk_cnt += 1;
        if (c->trk_prev <= 0 && tv > 0 && c->trk_arm) {
            if (c->trk_cnt > fs / 2000.f && c->trk_cnt < fs / 25.f) { c->trk_period += 0.3f * (c->trk_cnt - c->trk_period); c->trk_hz = fs / c->trk_period; }
            c->trk_cnt = 0; c->trk_arm = 0; c->div_ff ^= 1; if (c->div_ff) c->div_ff2 ^= 1;
        }
        if (tv < -0.002f) c->trk_arm = 1;
        c->trk_prev = tv;
        /* ---- cutoffs ---- */
        float t_mul = p->transpose == 0 ? 2.f : p->transpose == 2 ? (c->div_ff ? 2.f : 1.f) : 1.f;
        float f1 = fa.f0, f2 = fb.f0;
        if (p->track != 1) {           /* TRACK: F2 follows the pitch (FREQ 2 = offset), F1 slaves via HARM. */
            float base = c->trk_hz * (p->track == 2 ? 0.5f : 1.f);
            f2 = base * fb.f0 / F1_F0_AT5;
            if (p->harm > 0 && p->harm < 12) f1 = f2 / HARM_RATIO[p->harm];
        } else if (p->harm > 0 && p->harm < 12) f2 = f1 * HARM_RATIO[p->harm];
        float m1 = lfo_oct + b.env1 * env, m2 = lfo_oct + ((p->harm > 0 && p->track == 1) ? b.env1 : b.env2) * env;
        float fc1 = f1 * exp2f(m1) * t_mul, fc2 = f2 * exp2f(m2) * t_mul;
        c->fc1_disp = fc1;
        /* FM signal: internal = the stage input, SC = the sidechain; QUINT/OCTAVER/TRACK picks a divided source */
        float lim = p->sens_lim == 2 ? LIMIT_GAIN : 1.f;
        for (int ch = 0; ch < (stereo ? 2 : 1); ch++) {
            sher_path *P = &c->p[ch];
            float src = ch ? in1 : m0;
            float dry = src;
            float x = src;
            if (p->pre_eq == 0) x = bq(&P->eq_hi, bq(&P->eq_mid2, bq(&P->eq_mid, bq(&P->eq_lo, x)))) * P->eq_mid_g;
            x *= b.trim;
            x = bq(&P->hi_sw, x) * (p->hi_eq == 0 ? HI_BOOST_LEVEL : p->hi_eq == 2 ? 1.f / HI_BOOST_LEVEL : 1.f);
            if (b.lbleed_g > 0) x += b.lbleed_g * bq(&P->bleed_hp[1], bq(&P->bleed_hp[0], tri));
            if (b.noise_g > 0) x += b.noise_g * noise_u(&P->rng);
            if (b.hum_g > 0) { float h = sinf(c->hum_ph) + HUM_H2 * sinf(2 * c->hum_ph) + HUM_H3 * sinf(3 * c->hum_ph); x += b.hum_g * h; }
            if (b.fmbleed_g > 0) x += b.fmbleed_g * sc;
            x *= b.gin;                    /* noise, hum and FM bleed follow the INPUT knob 1:1 (measured) */
            float fms = 0;
            if (p->fm_src != 1) {
                if (p->fm_src_sh == 1) fms = SAT_OG * SAT_CP * tanhf(x / SAT_CP);       /* OCTAVER (default): the stage output, as vørm */
                else if (p->fm_src_sh == 0) fms = (c->div_ff ? 1.f : -1.f) * FM_DIV_LEVEL;   /* QUINT: divided square */
                else { c->trk_osc += c->trk_hz * dt; c->trk_osc -= floorf(c->trk_osc); fms = sinf(2 * (float)M_PI * c->trk_osc) * FM_DIV_LEVEL; }
            }
            if (p->fm_src != 0) fms += fm_sc_sig * b.gin;
            float am_mod = 0;
            if (b.am_k > 0) {
                float ms = p->am_src == 0 ? P->f2_lp : am_sc_sig * b.gin;
                P->am_lp += am_lp_c * (ms - P->am_lp);
                am_mod = b.am_k * P->am_lp;       /* vørm: AM shows on both outputs (even harmonics): it acts after the stage, before the filters */
            }
            float o1, om;
            core_sample(c, P, p, &b, x, fms, fc1, fc2, lim, &o1, &om, am_mod);
            o1 *= c->ar * b.wet; om *= c->ar * b.wet;
            float d = dry * b.byp_d;
            o1 = (o1 * b.byp_w + d) * b.out; om = (om * b.byp_w + d) * b.out;
            if (p->power == 1) { o1 = om = dry; }
            if (!stereo) {
                float l, r;
                if (p->outputs == 0) l = r = o1; else if (p->outputs == 1) l = r = om; else { l = o1; r = om; }
                outl[i] = l; outr[i] = r;
            } else {
                float v = p->stereo_out == 0 ? om : o1;
                if (ch == 0) outl[i] = v; else outr[i] = v;
            }
        }
        c->hum_ph += hum_w; if (c->hum_ph > 2 * (float)M_PI) c->hum_ph -= 2 * (float)M_PI;
        /* width (mid/side), then the output safety on both sides */
        float l = outl[i], r = outr[i], mid = 0.5f * (l + r), side = 0.5f * (l - r) * p->width;
        l = mid + side; r = mid - side;
        if (p->power != 1) { l = safety(p->safety, l, b.ceil_lin, &lim_env[0]); r = safety(p->safety, r, b.ceil_lin, &lim_env[1]); }
        outl[i] = l; outr[i] = r;
        /* input meter for the header (stage input, dBFS) */
        float a = fabsf(m0 * b.trim * b.gin); c->meter_in = a > c->meter_in ? a : c->meter_in * 0.99995f;
    }
}
