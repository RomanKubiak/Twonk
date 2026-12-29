/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Frame-level CBR rate control of tool/henc.c (-b), in integer fixed point
 * so it can run in the kernel (no FPU, no libm). Same model and constants:
 * bits = X / qstep(qp), X tracked separately for I and P frames, a 1-second
 * VBV drained at the target rate, the frame budget steering the fill towards
 * 40% over half a second, and up to 3 re-encodes of a frame that would
 * overflow the VBV. test_rc.c checks it against a float copy of henc's code.
 *
 * Included by amvenc_v4l2.c (kernel) and test_rc.c (Mac); needs s32/s64/u64
 * and bool from the includer.
 */
#ifndef AMVL_RC_H
#define AMVL_RC_H

struct amvl_rc {
	/* settings */
	s64 bitrate;		/* bit/s; 0 = constant QP */
	u32 fps_num, fps_den;	/* frame rate num/den (fps = num/den) */
	int qmin, qmax, qp_init;
	/* state */
	s64 fill;		/* VBV fill, bits */
	u64 xi, xp;		/* complexity bits*qstep, Q16; 0 = unknown */
	int qp_i, qp_p;
	u32 overflows;
};

/* floor(65536 * log2(x)), x > 0 */
static inline s64 amvl_log2_q16(u64 x)
{
	int n = 63 - __builtin_clzll(x), i;
	u64 m = n >= 30 ? x >> (n - 30) : x << (30 - n);	/* [1, 2) in Q30 */
	s64 r = (s64)n << 16;

	for (i = 15; i >= 0; i--) {
		m = (m * m) >> 30;
		if (m >= (2ULL << 30)) {
			m >>= 1;
			r |= 1 << i;
		}
	}
	return r;
}

/* qstep(qp) = 2^((qp - 12) / 6), Q16 */
static inline u64 amvl_qstep_q16(int qp)
{
	static const u32 p6[6] = { 65536, 73562, 82570, 92682, 104032, 116772 };
	int e = qp - 12, q = e >= 0 ? e / 6 : -((5 - e) / 6), r = e - 6 * q;

	return q >= 0 ? (u64)p6[r] << q : p6[r] >> -q;
}

/* lround() / ceil() of a Q16 value */
static inline int amvl_round_q16(s64 v)
{
	return v >= 0 ? (int)((v + 32768) >> 16) : -(int)((-v + 32768) >> 16);
}

static inline int amvl_ceil_q16(s64 v)
{
	return v >= 0 ? (int)((v + 65535) >> 16) : -(int)((-v) >> 16);
}

static inline int amvl_clampi(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

/* bits per frame and VBV size */
static inline s64 amvl_rc_T(const struct amvl_rc *rc)
{
	return rc->bitrate * rc->fps_den / rc->fps_num;
}

static inline void amvl_rc_reset(struct amvl_rc *rc)
{
	rc->fill = 0;
	rc->xi = rc->xp = 0;
	rc->qp_i = rc->qp_p = rc->qp_init;
	rc->overflows = 0;
}

/* QP for the next frame (henc main loop, before encode_frame()) */
static inline int amvl_rc_qp(const struct amvl_rc *rc, bool idr)
{
	s64 T, B, budget;
	u64 X;
	int fq;

	if (rc->bitrate <= 0)
		return amvl_clampi(rc->qp_init, rc->qmin, rc->qmax);
	T = amvl_rc_T(rc);
	B = rc->bitrate;
	/* budget = T - (fill - 0.4 B) / (fps * 0.5) */
	budget = T - (rc->fill - B * 2 / 5) * 2 * rc->fps_den / rc->fps_num;
	if (idr)
		budget *= (rc->xp && rc->xi) ?
			amvl_clampi((int)((rc->xi + rc->xp / 2) / rc->xp), 2, 8) : 4;
	if (budget < T / 5)
		budget = T / 5;
	if (budget < 1)
		budget = 1;
	X = idr ? rc->xi : rc->xp;
	if (X) {
		/* 12 + 6 log2(X / budget); X is Q16 */
		s64 l = amvl_log2_q16(X) - (16LL << 16) - amvl_log2_q16((u64)budget);

		fq = amvl_round_q16((12LL << 16) + 6 * l);
		if (!idr)
			fq = amvl_clampi(fq, rc->qp_p - 2,
					 rc->qp_p + (rc->fill * 5 > B * 4 ? 6 : 3));
	} else {
		/* first frame of this type: initial QP for I, I QP + 2 for P */
		fq = idr ? rc->qp_init : rc->qp_i + 2;
	}
	return amvl_clampi(fq, rc->qmin, rc->qmax);
}

/*
 * After an encode of sz bytes at qp: the QP to re-encode the same frame
 * with, or 0 to keep it. re = re-encodes already done for this frame.
 */
static inline int amvl_rc_reencode(const struct amvl_rc *rc, int qp, s64 sz, int re)
{
	s64 T, B, room, d;
	int step;

	if (rc->bitrate <= 0 || qp >= rc->qmax || re >= 3)
		return 0;
	T = amvl_rc_T(rc);
	B = rc->bitrate;
	if (rc->fill + 8 * sz <= B + T)
		return 0;
	/* jump by what the model says the overshoot needs, at least +2 */
	room = B + T - rc->fill;
	d = room > T / 2 ? room : T / 2;
	if (d < 1)
		d = 1;
	step = amvl_ceil_q16(6 * (amvl_log2_q16((u64)(8 * sz)) - amvl_log2_q16((u64)d)));
	return amvl_clampi(qp + (step > 2 ? step : 2), rc->qmin, rc->qmax);
}

/* account a frame that was kept (henc after fwrite) */
static inline void amvl_rc_update(struct amvl_rc *rc, bool idr, int qp, s64 sz)
{
	s64 bits = 8 * sz;
	u64 x = (u64)bits * amvl_qstep_q16(qp);

	if (rc->bitrate <= 0)
		return;
	if (idr) {
		rc->xi = rc->xi ? (rc->xi + x) / 2 : x;
		rc->qp_i = qp;
	} else {
		rc->xp = rc->xp ? (6 * rc->xp + 4 * x) / 10 : x;
		rc->qp_p = qp;
	}
	rc->fill += bits - amvl_rc_T(rc);
	if (rc->fill < 0)
		rc->fill = 0;	/* underflow: real CBR would pad; this sends less */
	if (rc->fill > rc->bitrate) {
		rc->overflows++;	/* the frame broke CBR; do not pay for it forever */
		rc->fill = rc->bitrate;
	}
}

#endif
