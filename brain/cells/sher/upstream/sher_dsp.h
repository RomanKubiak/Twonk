/* SHER sound core: a Sherman Filterbank 2 model voiced on measurements of vørm fb01 0.29.3.
 * Own code (PolyForm Noncommercial 1.0.0). Host rate 44.1 kHz; the nonlinear part runs oversampled. */
#pragma once
#include <stdint.h>

#define SHER_MAXOS 8

typedef struct { float b[5], z[2]; } bq_t;                    /* biquad, transposed direct form II */

typedef struct {                                               /* one signal path (mono, or one side in stereo) */
    bq_t up[2], dn1[2], dn2[2];                                /* oversampling filters (input, Out1, Main) */
    bq_t eq_lo, eq_mid, eq_mid2, eq_hi, hi_sw;                 /* pre-EQ, HI BOOST/CUT */
    float eq_mid_g;
    bq_t bleed_hp[2];                                          /* LFO bleed 40 Hz 24 dB/oct high-pass */
    float sat_dc;                                              /* input stage output-DC follower */
    float f1_ic1, f1_ic2, f1_bp, f1_lp, f1_sc;                 /* filter 1 */
    float f2_ic1, f2_ic2, f2_bp, f2_lp;                        /* filter 2 */
    float main_dc, asym_dc;                                    /* DC blocks */
    float fol_env, fol_lo, fol_hi;                             /* envelope follower, focus split */
    float am_lp;                                               /* AM modulator smoothing */
    uint32_t rng;                                              /* noise */
} sher_path;

typedef struct {
    float fs;
    int os, os_bq;                                             /* oversampling factor, filters built for it */
    sher_path p[2];
    /* shared modulators */
    double lfo_ph; float lfo_out;
    float adsr, ar, ar_u;                                      /* envelope values; AR position on its measured curve */
    float lim_env[2];                                          /* output limiter gains */
    int adsr_st, ar_st;                                        /* 0 idle 1 attack 2 decay/hold 3 release */
    float trig_lvl, trig_sc_lvl;                               /* audio trigger detectors */
    int gate_adsr_audio, gate_ar_audio, midi_adsr, midi_ar;    /* gate sources */
    int block_adsr, block_ar, fast_a_adsr, fast_a_ar, fast_r_adsr, fast_r_ar;
    float hum_ph;
    /* pitch tracker and dividers (TRACK, + QUINT, QUINT/OCTAVER/TRACK) */
    float trk_lp1, trk_lp2, trk_prev, trk_period, trk_cnt, trk_hz; int trk_arm;
    int div_ff, div_ff2; float div_prev;
    float trk_osc;
    /* smoothed controls */
    float sm_byp, sm_wet, sm_out;
    /* host tempo */
    double bpm;
    /* readouts */
    float meter_in, meter_hold, fc1_disp;
} sher_core;

typedef struct {                                               /* all controls, in panel units */
    float input, fm, trig, adsr_a, adsr_d, adsr_s, adsr_r, fol_sens, lfo_speed, lfo_depth, am, ar_a, ar_r, par_ser, byp_eff;
    float f1_freq, f1_env, f1_reso, f1_lbh, f1_corr, f2_freq, f2_env, f2_reso, f2_lbh, f2_corr;
    int harm, hi_eq, sens_lim, transpose, track, fm_src_sh, ar_trig;
    int mod_src, a_rng, d_rng, r_rng, cont_t, adsr_fast, ar_on, ar_fast, audio_adsr, audio_ar, fol_src, trig_src;
    int fm_src, fm_bus, am_src, am_bus, lfo_sync;
    float trim, noise, hum, fm_bleed, fm_sc, am_sc, lfo_bleed, a2spd, a2dep, fol_a, fol_r, fol_focus, out1_main, asym;
    float wet, output, eq_low, eq_mid, eq_hi, eq_lof, eq_hif, width, ceiling;
    int character, voicing, outputs, quality, eco, safety, mono_in, stereo_in, stereo_out, curve, pre_eq, power;
} sher_params;

void sher_init(sher_core *c, float fs);
void sher_midi(sher_core *c, const uint8_t *m, int len);      /* trigger notes on channel 16 (vørm/hardware table) */
void sher_process(sher_core *c, const sher_params *p, const float *inl, const float *inr, float *outl, float *outr, int n);
