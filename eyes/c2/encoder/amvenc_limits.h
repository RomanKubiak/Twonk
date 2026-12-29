/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * amvenc_limits.h: the supported envelope of amvenc.ko (HARDEN.md), shared by
 * the module and by tool/henc.c, and unit-tested on the host (tool/test_limits.c).
 * Plain C with no includes, so it builds in the kernel and in userspace.
 *
 * 1. Input formats and the bytes MFDIN reads for one frame (from the vendor
 *    set_input_format()/mfdin_basic()).
 * 2. The output rule. The GXL ucode cannot drain or wrap a full bitstream
 *    buffer (re/RE2-REPORT.md 2.2, the VB-full ISR at 1845-1848 only waits),
 *    so a frame larger than the buffer hangs the encoder. A frame may start
 *    only if its lowest QP is at or above amvenc_min_qp() for the picture size
 *    and buffer size.
 */
#ifndef AMVENC_LIMITS_H
#define AMVENC_LIMITS_H

/* vendor enum frame_fmt (vendor_encoder.h) values of the supported formats */
#define AMVENC_FMT_NV12		3
#define AMVENC_FMT_RGB888	6	/* packed 3 bytes per pixel */
#define AMVENC_FMT_RGBA8888	9	/* packed 4 bytes per pixel */

#define AMVENC_MAX_W 1920
#define AMVENC_MAX_H 1088

struct amvenc_layout {
	unsigned int stride;	/* bytes per row of the (first) plane */
	unsigned int rows;	/* rows MFDIN reads (padded to 16 for LOCAL_BUFF) */
	unsigned int bytes;	/* bytes MFDIN reads from the frame start */
	unsigned int line;	/* bytes per row of a packed input file row */
	unsigned int fsize;	/* bytes of one packed input file frame */
};

/*
 * Layout of one input frame of w x h in format fmt. local = 1: LOCAL_BUFF
 * (frame at the start of the "dct" area, picsize_y padded to 16); local = 0:
 * PHYSICAL_BUFF (picsize_y = h). Returns 0, or -1 for an unsupported format
 * or size.
 */
static inline int amvenc_layout(int fmt, unsigned int w, unsigned int h, int local,
				struct amvenc_layout *l)
{
	unsigned int pw = (w + 15) & ~15u;

	if (w < 16 || h < 16 || w > AMVENC_MAX_W || h > AMVENC_MAX_H)
		return -1;
	l->rows = local ? (h + 15) & ~15u : h;
	switch (fmt) {
	case AMVENC_FMT_NV12:
		if (h % 2)
			return -1;
		/* Y canvas, then the UV canvas at stride x rows, rows / 2 high */
		l->stride = (w + 31) & ~31u;
		l->bytes = l->stride * l->rows / 2 * 3;
		l->line = w;
		l->fsize = w * h / 2 * 3;
		return 0;
	case AMVENC_FMT_RGB888:
		/* iformat 1: one canvas, width pw * 3 aligned to 32 */
		l->stride = (pw * 3 + 31) & ~31u;
		l->line = w * 3;
		break;
	case AMVENC_FMT_RGBA8888:
		/* iformat 12: linear input, pw * 4 bytes per line */
		l->stride = pw * 4;
		l->line = w * 4;
		break;
	default:
		return -1;
	}
	l->bytes = l->stride * l->rows;
	l->fsize = l->line * h;
	return 0;
}

/*
 * Largest frame seen per QP, in bytes per macroblock, over the worst-case
 * content measured on the stick (HARDEN.md "Output buffer rule"): full-range
 * random noise, I and P frames. Index = QP 0..51. Must not increase with QP
 * (test_limits checks this).
 */
static const unsigned short amvenc_worst_bpm[52] = {
	/* measured with a noise sweep on the stick, 2026-11-27; harden/worst.py builds the table:
	 * max of uniform and binary (0/255) noise, I and P, 1080p and 720p */
	817, 792, 760, 736, 713, 691, 669, 649, 625, 609,
	588, 570, 552, 536, 517, 505, 483, 468, 449, 437,
	422, 410, 390, 375, 358, 348, 333, 319, 306, 291,
	285, 276, 266, 254, 248, 237, 228, 223, 211, 206,
	198, 191, 181, 177, 170, 159, 152, 146, 137, 133,
	120, 115,
};
#define AMVENC_DEFAULT_BS	(8192u * 1024)	/* amvenc.ko bs_kib default: every QP fits at 1920x1088 */
#define AMVENC_MARGIN_PCT	125	/* headroom over the worst measured frame */
#define AMVENC_FIXED_BYTES	4096	/* slice headers (up to one per MB row), trailing bits */

static inline unsigned long long amvenc_worst_bytes(unsigned int w, unsigned int h, int qp)
{
	unsigned long long mbs = (unsigned long long)((w + 15) / 16) * ((h + 15) / 16);

	if (qp < 0)
		qp = 0;
	if (qp > 51)
		qp = 51;
	return mbs * amvenc_worst_bpm[qp] * AMVENC_MARGIN_PCT / 100 + AMVENC_FIXED_BYTES;
}

/* Lowest QP whose worst frame fits a bitstream buffer of bs bytes; 52 = none. */
static inline int amvenc_min_qp(unsigned int w, unsigned int h, unsigned long long bs)
{
	int qp;

	for (qp = 0; qp <= 51; qp++)
		if (amvenc_worst_bytes(w, h, qp) <= bs)
			return qp;
	return 52;
}

#endif
