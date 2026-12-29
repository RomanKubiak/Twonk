// SPDX-License-Identifier: GPL-2.0-only
/*
 * amvenc_v4l2: V4L2 mem2mem (stateful) H.264 encoder on the Amlogic GXL
 * HCODEC, for ffmpeg h264_v4l2m2m; here on the ODROID-C2 (S905, 6.18: README.md).
 *
 * The hardware side is amvenc.c (and the vendor encode code it pulls
 * in), compiled into this module unchanged, so fixes there reach this module
 * on the next build. Only its misc device is swapped for a V4L2 node, by
 * redefining misc_register()/misc_deregister() around the #include. The
 * platform device it registers is still called "amvenc_avc", so this module
 * and amvenc.ko cannot be loaded together (the second one fails).
 *
 * OUTPUT queue: NV12 (the only YUV layout the hardening envelope accepts), one plane, bytesperline = width (a multiple
 * of 32), UV right after height Y rows. Read by the encoder in place
 * (PHYSICAL_BUFF: dma-contig buffers, no copy), the same input path as
 * henc's two-slot mode. CAPTURE queue: Annex-B, SPS+PPS joined to every
 * IDR, copied by the CPU out of the encoder's bitstream buffer into
 * vmalloc buffers (no CMA). One stream at a time (one HCODEC).
 *
 * Rate control is henc's frame-level CBR (rc.h). The CBR table is filled in
 * the vendor layout with the vendor's mode costs (TUNING.md "-T 1"). The
 * The STICK-REPORT.md register tuning stays opt-in through amvenc.c's ovr_* parameters.
 *
 * The V4L2 plumbing (draining with an empty LAST buffer, the CMD_STOP
 * event, 6.12 helper use) follows devkeviny/meson-gxl-codecs
 * venc-h264/venc_v4l2.c at 78bfa06 (GPL-2.0; derived from
 * ray38080289/meson-sm1-codecs), hence GPL-2.0-only for this file.
 * See ../V4L2.md.
 */
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/platform_device.h>
#include <linux/mm.h>
#include <linux/namei.h>
#include <linux/vmstat.h>
#include <linux/workqueue.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-mem2mem.h>
#include <media/videobuf2-dma-contig.h>
#include <media/videobuf2-vmalloc.h>

static int amvl_register(void);
static void amvl_unregister(void);

#pragma push_macro("module_init")
#pragma push_macro("module_exit")
#undef module_init
#undef module_exit
#define module_init(f)
#define module_exit(f)
#define misc_register(m) amvl_register()
#define misc_deregister(m) amvl_unregister()
#include "amvenc.c"
#undef misc_register
#undef misc_deregister
#undef module_init
#undef module_exit
#pragma pop_macro("module_init")
#pragma pop_macro("module_exit")

#include "rc.h"

#define AMVL_NAME	"amvenc_v4l2"
#define MIN_W		64
#define MIN_H		64
#define MAX_W		1920
#define MAX_H		1088
#define HDR_MAX		256
/*
 * Lowest QP the controls accept: henc's -Q default. The hard limit is
 * g.qp_floor from amvenc_limits.h (picture size vs bitstream buffer), applied
 * to every frame on top of this.
 */
#define QP_FLOOR	18
#define CMD_WORDS	50

static uint timeout_ms = 1000;
module_param(timeout_ms, uint, 0644);
MODULE_PARM_DESC(timeout_ms, "per-frame hardware timeout (ms)");
static uint max_out_bufs = 4;
module_param(max_out_bufs, uint, 0644);
MODULE_PARM_DESC(max_out_bufs, "most OUTPUT (raw frame) buffers per stream");
static uint cma_reserve_mb = 8;
module_param(cma_reserve_mb, uint, 0644);
MODULE_PARM_DESC(cma_reserve_mb, "CmaFree to leave when sizing the OUTPUT queue (MiB)");
static uint max_errors = 3;
module_param(max_errors, uint, 0644);
MODULE_PARM_DESC(max_errors, "consecutive frame failures before the stream fails with EIO");
/*
 * amvenc.ko and amvjpeg.ko (JPEG.md) map the same GIC SPI 45 with
 * irq_create_of_mapping() and no refcount, so this module refuses to load
 * and to open while either is loaded. amvjpeg lists amvenc_v4l2 in its own
 * excl_mods for the reverse.
 */
static char *excl_mods = "amvenc,amvjpeg";
module_param(excl_mods, charp, 0444);
MODULE_PARM_DESC(excl_mods, "refuse to load/open while any of these modules is loaded");
/*
 * copy_in=1: the job copies the raw frame into amvenc.c's own input area
 * (LOCAL_BUFF, as henc's single-slot mode) and returns the OUTPUT buffer
 * before the encode starts, so ffmpeg can fill the next one meanwhile.
 * ffmpeg 5.1's h264_v4l2m2m keeps one frame in flight and only queues the
 * next after a buffer comes back: reading in place (copy_in=0) leaves the
 * encoder idle while ffmpeg prepares each frame (stick, 2026-11-27).
 */
static bool copy_in = true;
module_param(copy_in, bool, 0644);
MODULE_PARM_DESC(copy_in, "copy each frame into the encoder's buffer and return the OUTPUT buffer early");
static bool amvl_cached_out = true;
module_param_named(cached_out, amvl_cached_out, bool, 0644);
MODULE_PARM_DESC(cached_out, "OUTPUT buffers in cached memory (cleaned before each encode)");
static bool busy_check = true;
module_param(busy_check, bool, 0644);
MODULE_PARM_DESC(busy_check, "refuse open/streaming while the HCODEC is powered by someone else");
/* read-only counters for tests */
static uint frames_done, frame_errors, hw_restarts, streams;
module_param(frames_done, uint, 0444);
module_param(frame_errors, uint, 0444);
module_param(hw_restarts, uint, 0444);
module_param(streams, uint, 0444);
/* timing, microseconds summed since load: hardware (encode calls), whole job, idle between jobs */
static ulong us_hw, us_job, us_idle;
module_param(us_hw, ulong, 0444);
module_param(us_job, ulong, 0444);
module_param(us_idle, ulong, 0444);
static ktime_t t_last_end;

static const u16 amvl_cost[6] = { 0x655, 0x560, 0x520, 0x675, 0x570, 0x530 };

struct amvl_fmt {
	u32 fourcc;
	u32 hw_fmt;
};

static const struct amvl_fmt amvl_formats[] = {
	{ V4L2_PIX_FMT_NV12, FMT_NV12 },
};

struct amvl_buf {
	struct v4l2_m2m_buffer m2m;	/* first: vb2 allocates buf_struct_size */
	bool force_idr;
	int slot;			/* copy_in: input slot holding its copy, or -1 */
};

struct amvl_ctx {
	struct v4l2_fh fh;
	struct v4l2_ctrl_handler hdl;
	struct v4l2_ctrl *bitrate, *rc_enable, *gop, *qp_i, *qp_p, *qp_min, *qp_max;
	struct work_struct work;
	struct mutex done_lock;		/* job completion vs ENCODER_CMD */

	const struct amvl_fmt *fmt;
	u32 width, height, bpl;
	u32 fps_num, fps_den;
	enum v4l2_colorspace colorspace;
	enum v4l2_xfer_func xfer_func;
	enum v4l2_ycbcr_encoding ycbcr_enc;
	enum v4l2_quantization quantization;
	u32 out_seq, cap_seq;

	bool owner;		/* holds the HCODEC: g.open, the CMA buffer, ctx->wq */
	struct file hwf;	/* stands in for an open /dev/amvenc_avc */
	bool started;		/* powered, ucode loaded, SPS/PPS made */
	bool fatal;
	bool key_pending;	/* FORCE_KEY_FRAME: tag the next queued OUTPUT buffer */
	bool force_idr;		/* next frame must be an IDR (after an error) */
	u32 frame;		/* frames since the last IDR */
	u32 errors;		/* consecutive failures */
	struct encode_wq_s *wq;
	u8 hdr[HDR_MAX];
	u32 hdr_len;
	struct amvl_rc rc;
	ktime_t t_run;
	bool copy_in;		/* copy_in at queue init (decides the OUTPUT memory type) */
	/* copy_in slots (slot_lock): bit i = slot i in use; queued buffers without one */
	spinlock_t slot_lock;
	unsigned long slots;
	int unslotted;
	bool inflight;		/* a job has returned its OUTPUT buffer and is still encoding */
	bool stop_after;	/* CMD_STOP came during that: apply it when the job ends */
};

static struct {
	struct v4l2_device v4l2;
	struct video_device vfd;
	struct v4l2_m2m_dev *m2m;
	struct mutex vlock;		/* ioctls and queues */
	bool registered;
} d;

static inline struct amvl_ctx *fh_to_ctx(struct v4l2_fh *fh)
{
	return container_of(fh, struct amvl_ctx, fh);
}

static inline struct amvl_ctx *file_ctx(struct file *file)
{
	return fh_to_ctx(file->private_data);
}

static const struct amvl_fmt *amvl_find_fmt(u32 fourcc)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(amvl_formats); i++)
		if (amvl_formats[i].fourcc == fourcc)
			return &amvl_formats[i];
	return NULL;
}

/* raw buffer: Y at bpl x height, UV after it; padded to whole MB rows */
static u32 amvl_out_size(u32 bpl, u32 h)
{
	return bpl * ALIGN(h, 16) * 3 / 2;
}

/*
 * CAPTURE buffer: SPS/PPS plus the largest frame the encoder can make at
 * QP_FLOOR for this size (HARDEN.md's measured worst case + 25%), at most the
 * bitstream buffer. 1.9 MiB at 720p, 4.4 MiB at 1080p instead of 8 MiB.
 * A larger frame cannot leave the hardware (the QP floor holds it under the
 * table); if one did, the frame fails like a timeout.
 */
static u32 amvl_cap_size(u32 w, u32 h)
{
	u64 worst = min_t(u64, amvenc_worst_bytes(w, h, QP_FLOOR), (u64)bs_kib * 1024);

	return PAGE_ALIGN(worst + HDR_MAX);
}

/* HCODEC power on: AO sleep bits [1:0] not both set (same test as amvjpeg.c) */
static bool hcodec_powered(void)
{
	return (ao_rd(AO_RTI_GEN_PWR_SLEEP0) & 0x3) != 0x3;
}

static bool mod_loaded(const char *name)
{
	char p[MODULE_NAME_LEN + 16];
	struct path path;

	snprintf(p, sizeof(p), "/sys/module/%s", name);
	if (kern_path(p, LOOKUP_FOLLOW, &path))
		return false;
	path_put(&path);
	return true;
}

/* the name of a loaded module from excl_mods, or NULL */
static const char *excl_loaded(char *buf, size_t len)
{
	char *list, *s, *name;
	const char *hit = NULL;

	list = kstrdup(excl_mods, GFP_KERNEL);
	for (s = list; s && (name = strsep(&s, ",")) && !hit; )
		if (*name && mod_loaded(name)) {
			strscpy(buf, name, len);
			hit = buf;
		}
	kfree(list);
	return hit;
}

/* ---------- HCODEC ownership (g.lock) ---------- */

/*
 * The HCODEC, its CMA buffer and the vendor state come from amvenc_open(),
 * so the buffer layout stays whatever amvenc.c makes it. It only uses
 * file->private_data, so a private struct file stands in for /dev/amvenc_avc.
 */
static int amvl_claim(struct amvl_ctx *ctx)
{
	char name[MODULE_NAME_LEN];
	int ret = 0;

	mutex_lock(&g.lock);
	if (ctx->owner) {
		mutex_unlock(&g.lock);
		return 0;
	}
	ret = (busy_check && !g.open && hcodec_powered()) ? -EBUSY : 0;
	mutex_unlock(&g.lock);
	if (ret)
		return ret;
	if (excl_loaded(name, sizeof(name))) {
		dev_warn_ratelimited(&g.pdev->dev, "refused: module %s is loaded\n", name);
		return -EBUSY;
	}
	ret = amvenc_open(NULL, &ctx->hwf);	/* -EBUSY when another stream has it */
	if (ret)
		return ret;
	ctx->wq = ctx->hwf.private_data;
	ctx->owner = true;
	return 0;
}

/* power off; the next frame starts a new sequence (g.lock held) */
static void amvl_hw_off(struct amvl_ctx *ctx)
{
	if (ctx->owner && g.hw_on) {
		amvenc_avc_stop();
		g.hw_on = false;
	}
	ctx->started = false;
}

static void amvl_release_hw(struct amvl_ctx *ctx)
{
	if (!ctx->owner)
		return;
	ctx->started = false;
	amvenc_release(NULL, &ctx->hwf);	/* powers off, frees the buffer */
	ctx->wq = NULL;
	ctx->owner = false;
}

/* ---------- encoding (work, g.lock held) ---------- */

static void amvl_run(struct encode_wq_s *wq)
{
	wq->request.parent = wq;
	wq->hw_status = 0;
	wq->output_size = 0;
	amvenc_process(wq, &wq->request);
}

/* CONFIG_INIT + SEQUENCE, as the amvenc ioctls henc uses */
static int amvl_start_hw(struct amvl_ctx *ctx)
{
	struct encode_wq_s *wq = ctx->wq;
	u32 cmd[CMD_WORDS] = { ENCODER_SEQUENCE, UCODE_MODE_FULL, 0, AMVENC_FLUSH_FLAG_OUTPUT };
	u32 len;
	int r;

	if (ctx->width > wq->mem.bufspec.max_width || ctx->height > wq->mem.bufspec.max_height)
		return -EINVAL;
	wq->ucode_index = UCODE_MODE_FULL;
	wq->pic.rows_per_slice = (ctx->height + 15) / 16;	/* one slice per picture */
	wq->pic.encoder_width = ctx->width;
	wq->pic.encoder_height = ctx->height;
	/* the output-buffer envelope, as AMVENC_AVC_IOC_CONFIG_INIT */
	g.qp_floor = amvenc_min_qp(ctx->width, ctx->height, wq->mem.bufspec.bitstream.buf_size);
	if (g.qp_floor > 51)
		return -ERANGE;
	clock_level = ctx->width * ctx->height >= 1280 * 720 ? 6 : 5;
	avc_buffspec_init(wq);
	encode_manager.ucode_index = wq->ucode_index;
	r = amvenc_avc_start(wq, clock_level);
	if (r) {
		amvenc_avc_stop();
		return r;
	}
	g.hw_on = true;
	amvenc_dump_shared("after encoder poweron");	/* DECODER.md phase C */

	cmd[2] = v4l2_ctrl_g_ctrl(ctx->qp_i);
	if (convert_request(wq, cmd))
		return -EINVAL;
	amvl_run(wq);
	if (wq->hw_status != ENCODER_PICTURE_DONE)
		return -EIO;
	len = (wq->output_size >> 16) + (wq->output_size & 0xffff);
	if (!len || len > HDR_MAX)
		return -EIO;
	memcpy(ctx->hdr, (u8 *)g.buf_virt + wq->mem.bufspec.bitstream.buf_start, len);
	ctx->hdr_len = len;
	ctx->started = true;
	ctx->force_idr = true;
	return 0;
}

/*
 * CBR table in the vendor layout (libvpcodec Fill_CBR_Table; henc -T 1):
 * 16 tables x 128 B: 3 x 32 QP bytes, the six mode costs, 0x55aa, 0xaa55,
 * each group of four u16 reversed (ConvertTable2Risc).
 */
static void amvl_fill_cbr(u8 *cbr, int qp)
{
	const u16 c[8] = { amvl_cost[0], amvl_cost[1], amvl_cost[2], amvl_cost[3],
			   amvl_cost[4], amvl_cost[5], 0x55aa, 0xaa55 };
	int t, i, k;

	for (t = 0; t < 16; t++) {
		u8 *tb = cbr + t * 128;
		u16 *s = (u16 *)(tb + 96);

		memset(tb, qp, 96);
		for (i = 0; i < 2; i++)
			for (k = 0; k < 4; k++)
				s[i * 4 + k] = c[i * 4 + 3 - k];
		memset(tb + 112, 0, 16);
	}
}

/*
 * The hardening build's per-frame envelope (HARDEN.md), before the hardware starts.
 * port_check_request() refuses a PHYSICAL_BUFF input outside amvenc.c's own
 * buffer, which a vb2 OUTPUT buffer always is. So it is asked about the same
 * request as LOCAL_BUFF, which runs its format check and its QP floor check
 * (16 CBR tables, host QP tables, request QP) but not the address check; the
 * input range is checked here against the vb2 plane instead. The plane is
 * this queue's own MMAP allocation or a dmabuf mapped for this device, and
 * buf_prepare() checked its size and the 32-bit limit.
 */
static int amvl_check(struct amvl_ctx *ctx, struct vb2_buffer *vb)
{
	struct encode_wq_s *wq = ctx->wq;
	struct encode_request_s req = wq->request;
	struct amvenc_layout l;

	if (!vb)	/* copy_in: the frame is in amvenc.c's own buffer: check it as henc's */
		return port_check_request(wq, &wq->request);
	if (amvenc_layout(req.fmt, ctx->width, ctx->height, 0, &l) ||
	    l.stride != ctx->bpl || l.bytes > vb2_plane_size(vb, 0) ||
	    req.src != (u32)vb2_dma_contig_plane_dma_addr(vb, 0))
		return -EINVAL;
	req.type = LOCAL_BUFF;
	return port_check_request(wq, &req);
}

/*
 * copy_in: two input slots inside amvenc.c's own buffer, the ones henc's
 * two-slot mode uses: the vendor "dct" area (8 MiB) and the unused "scale"
 * area (3 MiB; 1920x1088 NV12 is 3,133,440 B). Frames go in as
 * PHYSICAL_BUFF (h rows, UV right after Y, the V4L2 single-plane layout),
 * so one memcpy. A buffer is copied in buf_queue(), in the queuing
 * thread, while the encoder works on the other slot; one that found no
 * free slot is copied when its job starts.
 */
#define NSLOT 2
static u32 amvl_slot_off(struct amvl_ctx *ctx, int i)
{
	return i ? ctx->wq->mem.bufspec.scale_buff.buf_start : ctx->wq->mem.bufspec.dct.buf_start;
}

static int amvl_copy_in(struct amvl_ctx *ctx, struct vb2_buffer *vb, int slot)
{
	u8 *in = vb2_plane_vaddr(vb, 0);

	if (!in || !g.buf_virt)
		return -EFAULT;
	memcpy((u8 *)g.buf_virt + amvl_slot_off(ctx, slot), in, ctx->bpl * ctx->height * 3 / 2);
	return 0;
}

/* a free slot, or -1; slot_lock held */
static int amvl_take_slot(struct amvl_ctx *ctx)
{
	int i = find_first_zero_bit(&ctx->slots, NSLOT);

	if (i >= NSLOT)
		return -1;
	__set_bit(i, &ctx->slots);
	return i;
}

static void amvl_put_slot(struct amvl_ctx *ctx, int i)
{
	unsigned long flags;

	if (i < 0)
		return;
	spin_lock_irqsave(&ctx->slot_lock, flags);
	__clear_bit(i, &ctx->slots);
	spin_unlock_irqrestore(&ctx->slot_lock, flags);
}

/* one picture: from vb in place, or (vb NULL) from input slot; bytes or -errno */
static long amvl_encode(struct amvl_ctx *ctx, struct vb2_buffer *vb, int slot, bool idr, int qp)
{
	u32 src = vb ? (u32)vb2_dma_contig_plane_dma_addr(vb, 0) :
		       (u32)g.buf_phys + amvl_slot_off(ctx, slot);
	long r;
	struct encode_wq_s *wq = ctx->wq;
	u32 cmd[CMD_WORDS] = { 0 };
	u32 st;

	amvl_fill_cbr((u8 *)g.buf_virt + wq->mem.bufspec.cbr_info.buf_start, qp);
	cmd[0] = idr ? ENCODER_IDR : ENCODER_NON_IDR;
	cmd[1] = UCODE_MODE_FULL;
	cmd[2] = PHYSICAL_BUFF;
	cmd[3] = ctx->fmt->hw_fmt;
	cmd[4] = src;
	cmd[5] = ctx->bpl * ctx->height * 3 / 2;
	cmd[6] = qp;
	cmd[7] = AMVENC_FLUSH_FLAG_INPUT | AMVENC_FLUSH_FLAG_OUTPUT;
	cmd[8] = timeout_ms;
	cmd[13] = ctx->width;
	cmd[14] = ctx->height;
	cmd[44] = 16;	/* CBR region block_w/h, long_th, start table: vendor defaults */
	cmd[45] = 9;
	cmd[46] = 4;
	cmd[47] = 8;
	if (convert_request(wq, cmd))
		return -EINVAL;
	r = amvl_check(ctx, vb);
	if (r)
		return r;
	/*
	 * meson_vdec rewrites DOS_GCLK_EN0 as a whole, which clears the
	 * HCODEC gates (devkeviny README); re-assert them, as avc_k_frame()
	 * there does. Idempotent. Under the DOS lock shared with our
	 * meson_vdec (stock meson_vdec still rewrites the word unserialized).
	 */
	shared_dos_rmw(DOS_GCLK_EN0, 0x7fff << 12, 0x7fff << 12);
	amvl_run(wq);
	st = wq->hw_status;
	/* this ucode reports IDR_DONE for P frames too */
	if (st != ENCODER_IDR_DONE && st != ENCODER_NON_IDR_DONE)
		return -ETIMEDOUT;
	if (!wq->output_size || wq->output_size > wq->mem.bufspec.bitstream.buf_size)
		return -EIO;
	return wq->output_size;
}

/* AMVENC_AVC_IOC_SUBMIT: the frame was kept */
static void amvl_submit(struct encode_wq_s *wq, bool idr)
{
	u32 t;

	if (idr) {
		wq->pic.idr_pic_id++;
		if (wq->pic.idr_pic_id > 65535)
			wq->pic.idr_pic_id = 0;
		wq->pic.pic_order_cnt_lsb = 2;
		wq->pic.frame_number = 1;
	} else {
		wq->pic.frame_number++;
		wq->pic.pic_order_cnt_lsb += 2;
		if (wq->pic.frame_number > 65535)
			wq->pic.frame_number = 0;
	}
	t = wq->mem.dblk_buf_canvas;
	wq->mem.dblk_buf_canvas = wq->mem.ref_buf_canvas;
	wq->mem.ref_buf_canvas = t;
}

static void amvl_rc_settings(struct amvl_ctx *ctx)
{
	struct amvl_rc *rc = &ctx->rc;

	rc->bitrate = v4l2_ctrl_g_ctrl(ctx->rc_enable) ? v4l2_ctrl_g_ctrl(ctx->bitrate) : 0;
	rc->fps_num = ctx->fps_num;
	rc->fps_den = ctx->fps_den;
	rc->qmin = max_t(int, v4l2_ctrl_g_ctrl(ctx->qp_min), g.qp_floor);
	rc->qmax = max(rc->qmin, (int)v4l2_ctrl_g_ctrl(ctx->qp_max));
}

static void amvl_send_eos(struct amvl_ctx *ctx)
{
	static const struct v4l2_event ev = { .type = V4L2_EVENT_EOS };
	struct v4l2_m2m_ctx *m2m = ctx->fh.m2m_ctx;
	struct vb2_v4l2_buffer *last = v4l2_m2m_dst_buf_remove(m2m);

	/*
	 * End with an empty LAST buffer (devkeviny: newer ffmpeg drops data
	 * that comes with LAST). No free one: the next queued one gets it.
	 */
	if (last) {
		vb2_set_plane_payload(&last->vb2_buf, 0, 0);
		last->sequence = ctx->cap_seq++;
		v4l2_m2m_last_buffer_done(m2m, last);
	} else {
		m2m->next_buf_last = true;
	}
	v4l2_event_queue_fh(&ctx->fh, &ev);
}

static void amvl_work(struct work_struct *work)
{
	struct amvl_ctx *ctx = container_of(work, struct amvl_ctx, work);
	struct v4l2_m2m_ctx *m2m = ctx->fh.m2m_ctx;
	struct vb2_v4l2_buffer *src, *dst;
	struct amvl_buf *sb;
	bool idr = false, kept = false, last = false, src_done = false;
	unsigned long flags;
	int slot = -1;
	long sz = 0;
	int qp = 0, nq, re = 0, ret = 0;
	ktime_t t0;
	u32 gop, need;

	src = v4l2_m2m_next_src_buf(m2m);
	dst = v4l2_m2m_next_dst_buf(m2m);
	sb = container_of(src, struct amvl_buf, m2m.vb);
	need = ctx->bpl * ctx->height * 3 / 2;

	if (ctx->fatal || !ctx->owner) {
		ret = -EIO;
		goto done;
	}
	if (vb2_get_plane_payload(&src->vb2_buf, 0) < need) {
		dev_warn(&g.pdev->dev, "frame %u: %lu bytes, need %u\n", ctx->out_seq,
			 vb2_get_plane_payload(&src->vb2_buf, 0), need);
		ret = -EINVAL;
		goto done;
	}

	mutex_lock(&g.lock);
	if (!ctx->started) {
		ret = amvl_start_hw(ctx);
		if (ret) {
			dev_err(&g.pdev->dev, "encoder start failed: %d, %u in a row\n", ret,
				++ctx->errors);
			amvl_hw_off(ctx);
			hw_restarts++;
			if (ctx->errors >= max_errors)
				ctx->fatal = true;
			mutex_unlock(&g.lock);
			goto done;
		}
		amvl_rc_settings(ctx);
		ctx->rc.qp_init = v4l2_ctrl_g_ctrl(ctx->qp_i);
		amvl_rc_reset(&ctx->rc);
	}
	amvl_rc_settings(ctx);
	if (ctx->copy_in) {
		if (sb->slot < 0) {
			/* queued when no slot was free: copy now (serial with the encoder) */
			spin_lock_irqsave(&ctx->slot_lock, flags);
			sb->slot = amvl_take_slot(ctx);
			if (sb->slot >= 0)
				ctx->unslotted--;	/* else done: below does it */
			spin_unlock_irqrestore(&ctx->slot_lock, flags);
			ret = sb->slot < 0 ? -EBUSY : amvl_copy_in(ctx, &src->vb2_buf, sb->slot);
			if (ret) {
				dev_err(&g.pdev->dev, "frame %u: input copy failed: %d\n", ctx->out_seq, ret);
				mutex_unlock(&g.lock);
				goto done;
			}
		}
		slot = sb->slot;
		/* give the OUTPUT buffer back now; its timestamp goes to dst now */
		mutex_lock(&ctx->done_lock);
		v4l2_m2m_src_buf_remove(m2m);
		last = v4l2_m2m_is_last_draining_src_buf(m2m, src);
		src->sequence = ctx->out_seq++;
		v4l2_m2m_buf_copy_metadata(src, dst, false);
		v4l2_m2m_buf_done(src, VB2_BUF_STATE_DONE);
		ctx->inflight = true;
		src_done = true;
		mutex_unlock(&ctx->done_lock);
	}
	gop = v4l2_ctrl_g_ctrl(ctx->gop);
	idr = ctx->force_idr || sb->force_idr || (gop && ctx->frame >= gop);
	if (ctx->rc.bitrate)
		qp = amvl_rc_qp(&ctx->rc, idr);
	else
		qp = max_t(int, v4l2_ctrl_g_ctrl(idr ? ctx->qp_i : ctx->qp_p), g.qp_floor);
	t0 = ktime_get();
	for (;;) {
		sz = amvl_encode(ctx, src_done ? NULL : &src->vb2_buf, slot, idr, qp);
		if (sz < 0)
			break;
		nq = amvl_rc_reencode(&ctx->rc, qp, sz, re);
		if (!nq)
			break;
		qp = nq;
		re++;
	}
	us_hw += ktime_us_delta(ktime_get(), t0);
	/* cannot happen with amvl_cap_size() and the QP floor; if it does, a failed frame */
	if (sz >= 0 && (idr ? ctx->hdr_len : 0) + sz > vb2_plane_size(&dst->vb2_buf, 0))
		sz = -ENOSPC;
	if (sz < 0) {
		ret = sz;
		frame_errors++;
		ctx->errors++;
		/*
		 * A timeout: amvenc_process() already dumped, quiesced and did
		 * its light reset, so the references are gone. A refusal
		 * (-EINVAL/-ERANGE from the envelope) never started the
		 * hardware; it repeats, so it ends the stream after max_errors.
		 */
		ctx->force_idr = true;
		dev_warn(&g.pdev->dev, "frame %u (%s, qp %d) failed: %d, %u in a row\n",
			 ctx->out_seq, idr ? "IDR" : "P", qp, ret, ctx->errors);
		if (ctx->errors >= 2) {
			/* the light reset did not help: full restart, new SPS/PPS */
			amvl_hw_off(ctx);
			hw_restarts++;
		}
		if (ctx->errors >= max_errors) {
			dev_err(&g.pdev->dev, "giving up after %u failed frames\n", ctx->errors);
			ctx->fatal = true;
		}
	} else {
		u8 *out = vb2_plane_vaddr(&dst->vb2_buf, 0);
		u32 hl = idr ? ctx->hdr_len : 0;

		if (hl)
			memcpy(out, ctx->hdr, hl);
		memcpy(out + hl, (u8 *)g.buf_virt + ctx->wq->mem.bufspec.bitstream.buf_start, sz);
		vb2_set_plane_payload(&dst->vb2_buf, 0, hl + sz);
		amvl_submit(ctx->wq, idr);
		amvl_rc_update(&ctx->rc, idr, qp, sz);
		ctx->frame = idr ? 1 : ctx->frame + 1;
		ctx->force_idr = false;
		ctx->errors = 0;
		kept = true;
		frames_done++;
	}
	mutex_unlock(&g.lock);

done:
	/*
	 * A failed frame returns its OUTPUT buffer with ERROR and keeps the
	 * CAPTURE buffer for the next one, so the stream loses that frame
	 * and goes on with an IDR. After max_errors in a row both queues
	 * fail with EIO.
	 */
	mutex_lock(&ctx->done_lock);
	if (!src_done) {
		src = v4l2_m2m_src_buf_remove(m2m);
		last = v4l2_m2m_is_last_draining_src_buf(m2m, src);
		src->sequence = ctx->out_seq++;
		if (ctx->copy_in && sb->slot < 0) {
			spin_lock_irqsave(&ctx->slot_lock, flags);
			ctx->unslotted--;
			spin_unlock_irqrestore(&ctx->slot_lock, flags);
		}
		slot = sb->slot;	/* failed before the encode: free its slot too */
	}
	amvl_put_slot(ctx, slot);
	if (kept) {
		dst = v4l2_m2m_dst_buf_remove(m2m);
		if (!src_done)
			v4l2_m2m_buf_copy_metadata(src, dst, false);
		dst->flags &= ~(V4L2_BUF_FLAG_KEYFRAME | V4L2_BUF_FLAG_PFRAME);
		dst->flags |= idr ? V4L2_BUF_FLAG_KEYFRAME : V4L2_BUF_FLAG_PFRAME;
		dst->field = V4L2_FIELD_NONE;
		dst->sequence = ctx->cap_seq++;
		v4l2_m2m_buf_done(dst, VB2_BUF_STATE_DONE);
	}
	if (!src_done)
		v4l2_m2m_buf_done(src, kept ? VB2_BUF_STATE_DONE : VB2_BUF_STATE_ERROR);
	ctx->inflight = false;
	if (ctx->stop_after) {
		/* CMD_STOP arrived while this frame was encoding: apply it now */
		struct v4l2_encoder_cmd ec = { .cmd = V4L2_ENC_CMD_STOP };

		ctx->stop_after = false;
		if (!v4l2_m2m_encoder_cmd(NULL, m2m, &ec) && !m2m->last_src_buf) {
			static const struct v4l2_event ev = { .type = V4L2_EVENT_EOS };

			v4l2_event_queue_fh(&ctx->fh, &ev);
		}
	}
	if (ctx->fatal) {
		vb2_queue_error(v4l2_m2m_get_src_vq(m2m));
		vb2_queue_error(v4l2_m2m_get_dst_vq(m2m));
	} else if (last) {
		amvl_send_eos(ctx);
	}
	mutex_unlock(&ctx->done_lock);
	t_last_end = ktime_get();
	us_job += ktime_us_delta(t_last_end, ctx->t_run);
	v4l2_m2m_job_finish(d.m2m, m2m);
}

static void amvl_device_run(void *priv)
{
	struct amvl_ctx *ctx = priv;

	ctx->t_run = ktime_get();
	if (t_last_end)
		us_idle += ktime_us_delta(ctx->t_run, t_last_end);
	schedule_work(&ctx->work);	/* encoding sleeps */
}

static const struct v4l2_m2m_ops amvl_m2m_ops = {
	.device_run = amvl_device_run,
};

/* ---------- vb2 ---------- */

static int amvl_queue_setup(struct vb2_queue *vq, unsigned int *nbuffers,
			    unsigned int *nplanes, unsigned int sizes[],
			    struct device *alloc_devs[])
{
	struct amvl_ctx *ctx = vb2_get_drv_priv(vq);
	u32 want;
	int ret;

	if (V4L2_TYPE_IS_OUTPUT(vq->type)) {
		u64 cma, keep = (u64)cma_reserve_mb << 20;
		unsigned int n;

		/* take the HCODEC (and its 20 MiB) before sizing the queue */
		ret = amvl_claim(ctx);
		if (ret)
			return ret;
		want = amvl_out_size(ctx->bpl, ctx->height);
		cma = (u64)global_zone_page_state(NR_FREE_CMA_PAGES) << PAGE_SHIFT;
		/* copy_in: vmalloc buffers, no CMA */
		n = ctx->copy_in ? max_out_bufs :
		    cma > keep ? div_u64(cma - keep, PAGE_ALIGN(want)) : 0;
		n = min3(n, max_out_bufs, *nbuffers + vb2_get_num_buffers(vq));
		if (n < 2 || n <= vb2_get_num_buffers(vq)) {
			dev_warn(&g.pdev->dev, "OUTPUT: no room for 2 buffers of %u B (CmaFree %llu MiB, reserve %u MiB)\n",
				 want, cma >> 20, cma_reserve_mb);
			return -ENOMEM;
		}
		*nbuffers = n - vb2_get_num_buffers(vq);
	} else {
		want = amvl_cap_size(ctx->width, ctx->height);
		*nbuffers = clamp(*nbuffers, 1U, 8U);	/* vmalloc, 2-4.6 MiB each */
	}
	if (*nplanes)
		return (*nplanes != 1 || sizes[0] < want) ? -EINVAL : 0;
	*nplanes = 1;
	sizes[0] = want;
	return 0;
}

static int amvl_buf_out_validate(struct vb2_buffer *vb)
{
	to_vb2_v4l2_buffer(vb)->field = V4L2_FIELD_NONE;
	return 0;
}

static int amvl_buf_prepare(struct vb2_buffer *vb)
{
	struct amvl_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	u32 need;

	if (!V4L2_TYPE_IS_OUTPUT(vb->type))
		return vb2_plane_size(vb, 0) < amvl_cap_size(ctx->width, ctx->height) ? -EINVAL : 0;
	need = amvl_out_size(ctx->bpl, ctx->height);
	if (vb2_plane_size(vb, 0) < need)
		return -EINVAL;
	/* the encoder takes 32-bit bus addresses (matters for imported dmabufs) */
	if (!ctx->copy_in && (u64)vb2_dma_contig_plane_dma_addr(vb, 0) + need > SZ_4G)
		return -EINVAL;
	return 0;
}

static void amvl_buf_queue(struct vb2_buffer *vb)
{
	struct amvl_ctx *ctx = vb2_get_drv_priv(vb->vb2_queue);
	struct vb2_v4l2_buffer *vbuf = to_vb2_v4l2_buffer(vb);
	struct amvl_buf *b = container_of(vbuf, struct amvl_buf, m2m.vb);

	if (V4L2_TYPE_IS_CAPTURE(vb->type) && vb2_is_streaming(vb->vb2_queue) &&
	    v4l2_m2m_dst_buf_is_last(ctx->fh.m2m_ctx)) {
		vb2_set_plane_payload(vb, 0, 0);
		vbuf->sequence = ctx->cap_seq++;
		v4l2_m2m_last_buffer_done(ctx->fh.m2m_ctx, vbuf);
		return;
	}
	if (V4L2_TYPE_IS_OUTPUT(vb->type)) {
		b->force_idr = READ_ONCE(ctx->key_pending);
		WRITE_ONCE(ctx->key_pending, false);
		b->slot = -1;
		if (ctx->copy_in) {
			unsigned long flags;

			/* only in queue order: never a slot for a buffer behind one without */
			spin_lock_irqsave(&ctx->slot_lock, flags);
			if (!ctx->unslotted)
				b->slot = amvl_take_slot(ctx);
			if (b->slot < 0)
				ctx->unslotted++;
			spin_unlock_irqrestore(&ctx->slot_lock, flags);
			/* copied before the job can see it; the encoder reads the other slot */
			if (b->slot >= 0 && amvl_copy_in(ctx, vb, b->slot)) {
				amvl_put_slot(ctx, b->slot);
				spin_lock_irqsave(&ctx->slot_lock, flags);
				b->slot = -1;
				ctx->unslotted++;
				spin_unlock_irqrestore(&ctx->slot_lock, flags);
			}
		}
	}
	v4l2_m2m_buf_queue(ctx->fh.m2m_ctx, vbuf);
}

static void amvl_return_bufs(struct amvl_ctx *ctx, struct vb2_queue *vq,
			     enum vb2_buffer_state state)
{
	struct vb2_v4l2_buffer *vbuf;

	for (;;) {
		vbuf = V4L2_TYPE_IS_OUTPUT(vq->type) ?
		       v4l2_m2m_src_buf_remove(ctx->fh.m2m_ctx) :
		       v4l2_m2m_dst_buf_remove(ctx->fh.m2m_ctx);
		if (!vbuf)
			break;
		v4l2_m2m_buf_done(vbuf, state);
	}
}

static int amvl_start_streaming(struct vb2_queue *vq, unsigned int count)
{
	struct amvl_ctx *ctx = vb2_get_drv_priv(vq);

	if (V4L2_TYPE_IS_OUTPUT(vq->type)) {
		int ret = amvl_claim(ctx);

		if (ret) {
			amvl_return_bufs(ctx, vq, VB2_BUF_STATE_QUEUED);
			return ret;
		}
		ctx->out_seq = 0;
		/*
		 * No reset of the slot state here: vb2 hands buffers queued
		 * before STREAMON to buf_queue() just before this call.
		 */
		ctx->fatal = false;
		ctx->errors = 0;
		ctx->frame = 0;
		streams++;
	} else {
		ctx->cap_seq = 0;
	}
	v4l2_m2m_update_start_streaming_state(ctx->fh.m2m_ctx, vq);
	return 0;
}

static void amvl_stop_streaming(struct vb2_queue *vq)
{
	struct amvl_ctx *ctx = vb2_get_drv_priv(vq);

	/* v4l2_m2m_streamoff() already waited for this context's job */
	flush_work(&ctx->work);
	amvl_return_bufs(ctx, vq, VB2_BUF_STATE_ERROR);
	if (V4L2_TYPE_IS_OUTPUT(vq->type)) {
		unsigned long flags;

		/* every OUTPUT buffer is back and no job runs: no slot is in use */
		spin_lock_irqsave(&ctx->slot_lock, flags);
		ctx->slots = 0;
		ctx->unslotted = 0;
		spin_unlock_irqrestore(&ctx->slot_lock, flags);
	}
	v4l2_m2m_update_stop_streaming_state(ctx->fh.m2m_ctx, vq);
	if (V4L2_TYPE_IS_OUTPUT(vq->type)) {
		if (v4l2_m2m_has_stopped(ctx->fh.m2m_ctx)) {
			static const struct v4l2_event ev = { .type = V4L2_EVENT_EOS };

			v4l2_event_queue_fh(&ctx->fh, &ev);
		}
		/* a new stream (maybe a new size) starts with SPS/PPS and an IDR */
		mutex_lock(&g.lock);
		amvl_hw_off(ctx);
		mutex_unlock(&g.lock);
	}
}

static const struct vb2_ops amvl_vb2_ops = {
	.queue_setup = amvl_queue_setup,
	.buf_out_validate = amvl_buf_out_validate,
	.buf_prepare = amvl_buf_prepare,
	.buf_queue = amvl_buf_queue,
	.start_streaming = amvl_start_streaming,
	.stop_streaming = amvl_stop_streaming,
	.wait_prepare = vb2_ops_wait_prepare,
	.wait_finish = vb2_ops_wait_finish,
};

static int amvl_queue_init(void *priv, struct vb2_queue *src, struct vb2_queue *dst)
{
	struct amvl_ctx *ctx = priv;
	int ret;

	ctx->copy_in = copy_in;	/* fixed for the life of this context */
	src->type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	src->drv_priv = ctx;
	src->buf_struct_size = sizeof(struct amvl_buf);
	src->ops = &amvl_vb2_ops;
	if (ctx->copy_in) {
		/*
		 * Only the CPU reads them: plain cached vmalloc memory, no
		 * CMA. (dma-contig buffers read at ~73 MB/s by the kernel
		 * copy on the stick: their kernel mapping is uncached.)
		 */
		src->io_modes = VB2_MMAP;
		src->mem_ops = &vb2_vmalloc_memops;
	} else {
		src->io_modes = VB2_MMAP | VB2_DMABUF;
		src->mem_ops = &vb2_dma_contig_memops;
		/*
		 * Cached MMAP buffers, cleaned to RAM in buf_prepare (no
		 * measurable effect on the stick, 2026-11-27).
		 */
		src->non_coherent_mem = amvl_cached_out;
	}
	src->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	src->lock = &d.vlock;
	src->dev = &g.pdev->dev;
	ret = vb2_queue_init(src);
	if (ret)
		return ret;

	dst->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	dst->io_modes = VB2_MMAP;
	dst->drv_priv = ctx;
	dst->buf_struct_size = sizeof(struct amvl_buf);
	dst->ops = &amvl_vb2_ops;
	dst->mem_ops = &vb2_vmalloc_memops;	/* filled by the CPU: no CMA */
	dst->timestamp_flags = V4L2_BUF_FLAG_TIMESTAMP_COPY;
	dst->lock = &d.vlock;
	dst->dev = &g.pdev->dev;
	return vb2_queue_init(dst);
}

/* ---------- ioctls ---------- */

static int amvl_querycap(struct file *file, void *fh, struct v4l2_capability *cap)
{
	strscpy(cap->driver, AMVL_NAME, sizeof(cap->driver));
	strscpy(cap->card, "Amlogic GXBB HCODEC H.264 encoder", sizeof(cap->card));
	strscpy(cap->bus_info, "platform:amvenc_avc", sizeof(cap->bus_info));
	return 0;
}

static int amvl_enum_fmt_out(struct file *file, void *fh, struct v4l2_fmtdesc *f)
{
	if (f->index >= ARRAY_SIZE(amvl_formats))
		return -EINVAL;
	f->pixelformat = amvl_formats[f->index].fourcc;
	return 0;
}

static int amvl_enum_fmt_cap(struct file *file, void *fh, struct v4l2_fmtdesc *f)
{
	if (f->index)
		return -EINVAL;
	f->pixelformat = V4L2_PIX_FMT_H264;
	f->flags = V4L2_FMT_FLAG_COMPRESSED;
	return 0;
}

static int amvl_enum_framesizes(struct file *file, void *fh, struct v4l2_frmsizeenum *fs)
{
	if (fs->index || (!amvl_find_fmt(fs->pixel_format) &&
			  fs->pixel_format != V4L2_PIX_FMT_H264))
		return -EINVAL;
	fs->type = V4L2_FRMSIZE_TYPE_STEPWISE;
	fs->stepwise.min_width = MIN_W;
	fs->stepwise.max_width = MAX_W;
	fs->stepwise.step_width = 32;
	fs->stepwise.min_height = MIN_H;
	fs->stepwise.max_height = MAX_H;
	fs->stepwise.step_height = 2;
	return 0;
}

static void amvl_fill_fmt(struct amvl_ctx *ctx, struct v4l2_pix_format_mplane *pix,
			  const struct amvl_fmt *fmt, u32 w, u32 h)
{
	pix->width = w;
	pix->height = h;
	pix->field = V4L2_FIELD_NONE;
	pix->num_planes = 1;
	pix->flags = 0;
	pix->colorspace = ctx->colorspace;
	pix->xfer_func = ctx->xfer_func;
	pix->ycbcr_enc = ctx->ycbcr_enc;
	pix->quantization = ctx->quantization;
	memset(pix->plane_fmt, 0, sizeof(pix->plane_fmt));
	memset(pix->reserved, 0, sizeof(pix->reserved));
	if (!fmt) {
		pix->pixelformat = V4L2_PIX_FMT_H264;
		pix->plane_fmt[0].sizeimage = amvl_cap_size(w, h);
		return;
	}
	pix->pixelformat = fmt->fourcc;
	/* the input canvas is ALIGN(w, 32) wide; w is already a multiple of 32 */
	pix->plane_fmt[0].bytesperline = ALIGN(w, 32);
	pix->plane_fmt[0].sizeimage = amvl_out_size(ALIGN(w, 32), h);
}

static int amvl_try_fmt_out(struct file *file, void *fh, struct v4l2_format *f)
{
	struct amvl_ctx *ctx = file_ctx(file);
	struct v4l2_pix_format_mplane *pix = &f->fmt.pix_mp;
	const struct amvl_fmt *fmt = amvl_find_fmt(pix->pixelformat);

	if (!fmt)
		fmt = &amvl_formats[0];
	amvl_fill_fmt(ctx, pix, fmt, clamp(ALIGN(pix->width, 32), MIN_W, MAX_W),
		      clamp(ALIGN(pix->height, 2), MIN_H, MAX_H));
	return 0;
}

static int amvl_g_fmt_out(struct file *file, void *fh, struct v4l2_format *f)
{
	struct amvl_ctx *ctx = file_ctx(file);

	amvl_fill_fmt(ctx, &f->fmt.pix_mp, ctx->fmt, ctx->width, ctx->height);
	return 0;
}

static int amvl_s_fmt_out(struct file *file, void *fh, struct v4l2_format *f)
{
	struct amvl_ctx *ctx = file_ctx(file);
	struct v4l2_pix_format_mplane *pix = &f->fmt.pix_mp;

	if (vb2_is_busy(v4l2_m2m_get_vq(ctx->fh.m2m_ctx, f->type)))
		return -EBUSY;
	/* keep the colour description userspace gives (echoed, not signalled: no VUI) */
	ctx->colorspace = pix->colorspace ? pix->colorspace : V4L2_COLORSPACE_REC709;
	ctx->xfer_func = pix->xfer_func;
	ctx->ycbcr_enc = pix->ycbcr_enc;
	ctx->quantization = pix->quantization;
	amvl_try_fmt_out(file, fh, f);
	ctx->fmt = amvl_find_fmt(pix->pixelformat);
	ctx->width = pix->width;
	ctx->height = pix->height;
	ctx->bpl = pix->plane_fmt[0].bytesperline;
	return 0;
}

static int amvl_fmt_cap(struct file *file, void *fh, struct v4l2_format *f)
{
	struct amvl_ctx *ctx = file_ctx(file);

	/* the coded size follows the OUTPUT format */
	amvl_fill_fmt(ctx, &f->fmt.pix_mp, NULL, ctx->width, ctx->height);
	return 0;
}

static int amvl_s_fmt_cap(struct file *file, void *fh, struct v4l2_format *f)
{
	struct amvl_ctx *ctx = file_ctx(file);

	if (vb2_is_busy(v4l2_m2m_get_vq(ctx->fh.m2m_ctx, f->type)))
		return -EBUSY;
	return amvl_fmt_cap(file, fh, f);
}

static int amvl_g_parm(struct file *file, void *fh, struct v4l2_streamparm *a)
{
	struct amvl_ctx *ctx = file_ctx(file);

	if (!V4L2_TYPE_IS_OUTPUT(a->type))
		return -EINVAL;
	a->parm.output.capability = V4L2_CAP_TIMEPERFRAME;
	a->parm.output.timeperframe.numerator = ctx->fps_den;
	a->parm.output.timeperframe.denominator = ctx->fps_num;
	return 0;
}

static int amvl_s_parm(struct file *file, void *fh, struct v4l2_streamparm *a)
{
	struct amvl_ctx *ctx = file_ctx(file);
	struct v4l2_fract *t = &a->parm.output.timeperframe;

	if (!V4L2_TYPE_IS_OUTPUT(a->type))
		return -EINVAL;
	/* 1..240 fps */
	if (t->numerator && t->denominator &&
	    t->denominator <= 240ULL * t->numerator && t->denominator >= t->numerator) {
		ctx->fps_den = t->numerator;
		ctx->fps_num = t->denominator;
	}
	return amvl_g_parm(file, fh, a);
}

static int amvl_encoder_cmd(struct file *file, void *fh, struct v4l2_encoder_cmd *ec)
{
	struct amvl_ctx *ctx = file_ctx(file);
	int ret;

	mutex_lock(&ctx->done_lock);
	/*
	 * copy_in: the frame being encoded has left the OUTPUT queue, so the
	 * core would take its CAPTURE buffer as the empty LAST one. Defer
	 * the STOP to the end of that job when nothing else is queued.
	 */
	if (ec->cmd == V4L2_ENC_CMD_STOP && ctx->inflight &&
	    !v4l2_m2m_num_src_bufs_ready(ctx->fh.m2m_ctx)) {
		ret = v4l2_m2m_ioctl_try_encoder_cmd(file, fh, ec);
		if (!ret)
			ctx->stop_after = true;
		mutex_unlock(&ctx->done_lock);
		return ret;
	}
	ret = v4l2_m2m_ioctl_encoder_cmd(file, fh, ec);
	/* nothing left to encode: the core ends the stream but sends no event */
	if (!ret && ec->cmd == V4L2_ENC_CMD_STOP && !ctx->fh.m2m_ctx->last_src_buf) {
		static const struct v4l2_event ev = { .type = V4L2_EVENT_EOS };

		v4l2_event_queue_fh(&ctx->fh, &ev);
	}
	mutex_unlock(&ctx->done_lock);
	return ret;
}

static int amvl_subscribe_event(struct v4l2_fh *fh, const struct v4l2_event_subscription *sub)
{
	if (sub->type == V4L2_EVENT_EOS)
		return v4l2_event_subscribe(fh, sub, 0, NULL);
	return v4l2_ctrl_subscribe_event(fh, sub);
}

static const struct v4l2_ioctl_ops amvl_ioctl_ops = {
	.vidioc_querycap = amvl_querycap,
	.vidioc_enum_fmt_vid_cap = amvl_enum_fmt_cap,
	.vidioc_enum_fmt_vid_out = amvl_enum_fmt_out,
	.vidioc_enum_framesizes = amvl_enum_framesizes,
	.vidioc_g_fmt_vid_cap_mplane = amvl_fmt_cap,
	.vidioc_try_fmt_vid_cap_mplane = amvl_fmt_cap,
	.vidioc_s_fmt_vid_cap_mplane = amvl_s_fmt_cap,
	.vidioc_g_fmt_vid_out_mplane = amvl_g_fmt_out,
	.vidioc_try_fmt_vid_out_mplane = amvl_try_fmt_out,
	.vidioc_s_fmt_vid_out_mplane = amvl_s_fmt_out,
	.vidioc_g_parm = amvl_g_parm,
	.vidioc_s_parm = amvl_s_parm,
	.vidioc_reqbufs = v4l2_m2m_ioctl_reqbufs,
	.vidioc_querybuf = v4l2_m2m_ioctl_querybuf,
	.vidioc_qbuf = v4l2_m2m_ioctl_qbuf,
	.vidioc_dqbuf = v4l2_m2m_ioctl_dqbuf,
	.vidioc_prepare_buf = v4l2_m2m_ioctl_prepare_buf,
	.vidioc_create_bufs = v4l2_m2m_ioctl_create_bufs,
	.vidioc_expbuf = v4l2_m2m_ioctl_expbuf,
	.vidioc_streamon = v4l2_m2m_ioctl_streamon,
	.vidioc_streamoff = v4l2_m2m_ioctl_streamoff,
	.vidioc_try_encoder_cmd = v4l2_m2m_ioctl_try_encoder_cmd,
	.vidioc_encoder_cmd = amvl_encoder_cmd,
	.vidioc_subscribe_event = amvl_subscribe_event,
	.vidioc_unsubscribe_event = v4l2_event_unsubscribe,
};

/* ---------- controls ---------- */

/* values are read when used; only the key frame button acts */
static int amvl_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct amvl_ctx *ctx = container_of(ctrl->handler, struct amvl_ctx, hdl);

	if (ctrl->id == V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME)
		WRITE_ONCE(ctx->key_pending, true);
	return 0;
}

static const struct v4l2_ctrl_ops amvl_ctrl_ops = {
	.s_ctrl = amvl_s_ctrl,
};

static int amvl_init_ctrls(struct amvl_ctx *ctx)
{
	struct v4l2_ctrl_handler *hdl = &ctx->hdl;
	const struct v4l2_ctrl_ops *ops = &amvl_ctrl_ops;

	v4l2_ctrl_handler_init(hdl, 14);
	ctx->bitrate = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_BITRATE,
					 100000, 40000000, 1, 4500000);
	ctx->rc_enable = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE,
					   0, 1, 1, 1);
	v4l2_ctrl_new_std_menu(hdl, ops, V4L2_CID_MPEG_VIDEO_BITRATE_MODE,
			       V4L2_MPEG_VIDEO_BITRATE_MODE_CBR,
			       ~BIT(V4L2_MPEG_VIDEO_BITRATE_MODE_CBR),
			       V4L2_MPEG_VIDEO_BITRATE_MODE_CBR);
	/* 0: only the first frame is an IDR */
	ctx->gop = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_GOP_SIZE, 0, 65535, 1, 60);
	ctx->qp_i = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_I_FRAME_QP,
				      QP_FLOOR, 51, 1, 28);
	ctx->qp_p = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_P_FRAME_QP,
				      QP_FLOOR, 51, 1, 28);
	/*
	 * Rate-control QP range, henc's -Q, default 18..40. ffmpeg always
	 * writes MIN 0 and MAX 51 unless -qmin/-qmax are given; integer
	 * controls clamp, so that becomes 18..46. Above ~40-46 this encoder
	 * makes more bits, not fewer (REPORT.md, TUNING.md), so 46 is the cap.
	 */
	ctx->qp_min = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_MIN_QP,
					QP_FLOOR, 46, 1, QP_FLOOR);
	ctx->qp_max = v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_MAX_QP,
					QP_FLOOR, 46, 1, 40);
	v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 0, 0, 0, 0);
	/* fixed by the ucode: no B frames, Baseline, level 4.0, headers with each IDR */
	v4l2_ctrl_new_std(hdl, ops, V4L2_CID_MPEG_VIDEO_B_FRAMES, 0, 0, 1, 0);
	v4l2_ctrl_new_std_menu(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_PROFILE,
			       V4L2_MPEG_VIDEO_H264_PROFILE_BASELINE,
			       ~BIT(V4L2_MPEG_VIDEO_H264_PROFILE_BASELINE),
			       V4L2_MPEG_VIDEO_H264_PROFILE_BASELINE);
	v4l2_ctrl_new_std_menu(hdl, ops, V4L2_CID_MPEG_VIDEO_H264_LEVEL,
			       V4L2_MPEG_VIDEO_H264_LEVEL_4_0,
			       ~BIT(V4L2_MPEG_VIDEO_H264_LEVEL_4_0),
			       V4L2_MPEG_VIDEO_H264_LEVEL_4_0);
	v4l2_ctrl_new_std_menu(hdl, ops, V4L2_CID_MPEG_VIDEO_HEADER_MODE,
			       V4L2_MPEG_VIDEO_HEADER_MODE_JOINED_WITH_1ST_FRAME,
			       ~BIT(V4L2_MPEG_VIDEO_HEADER_MODE_JOINED_WITH_1ST_FRAME),
			       V4L2_MPEG_VIDEO_HEADER_MODE_JOINED_WITH_1ST_FRAME);
	if (hdl->error) {
		int ret = hdl->error;

		v4l2_ctrl_handler_free(hdl);
		return ret;
	}
	ctx->fh.ctrl_handler = hdl;
	return 0;
}

/* ---------- file ops ---------- */

static int amvl_open(struct file *file)
{
	char name[MODULE_NAME_LEN];
	struct amvl_ctx *ctx;
	int ret;

	/* another HCODEC module is loaded, or someone else has the block powered */
	if (excl_loaded(name, sizeof(name)))
		return -EBUSY;
	mutex_lock(&g.lock);
	ret = (busy_check && !g.open && hcodec_powered()) ? -EBUSY : 0;
	mutex_unlock(&g.lock);
	if (ret)
		return ret;
	ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;
	ctx->fmt = &amvl_formats[0];
	ctx->width = 1280;
	ctx->height = 720;
	ctx->bpl = 1280;
	ctx->fps_num = 30;
	ctx->fps_den = 1;
	ctx->colorspace = V4L2_COLORSPACE_REC709;
	INIT_WORK(&ctx->work, amvl_work);
	mutex_init(&ctx->done_lock);
	spin_lock_init(&ctx->slot_lock);
	v4l2_fh_init(&ctx->fh, &d.vfd);
	ret = amvl_init_ctrls(ctx);
	if (ret)
		goto err_fh;
	ctx->fh.m2m_ctx = v4l2_m2m_ctx_init(d.m2m, ctx, amvl_queue_init);
	if (IS_ERR(ctx->fh.m2m_ctx)) {
		ret = PTR_ERR(ctx->fh.m2m_ctx);
		goto err_ctrls;
	}
	file->private_data = &ctx->fh;
	v4l2_fh_add(&ctx->fh, file);	/* 6.18: sets file->private_data too */
	return 0;

err_ctrls:
	v4l2_ctrl_handler_free(&ctx->hdl);
err_fh:
	v4l2_fh_exit(&ctx->fh);
	kfree(ctx);
	return ret;
}

static int amvl_release(struct file *file)
{
	struct amvl_ctx *ctx = file_ctx(file);

	mutex_lock(&d.vlock);
	v4l2_m2m_ctx_release(ctx->fh.m2m_ctx);
	mutex_unlock(&d.vlock);
	flush_work(&ctx->work);
	amvl_release_hw(ctx);
	v4l2_ctrl_handler_free(&ctx->hdl);
	v4l2_fh_del(&ctx->fh, file);
	v4l2_fh_exit(&ctx->fh);
	kfree(ctx);
	return 0;
}

static const struct v4l2_file_operations amvl_fops = {
	.owner = THIS_MODULE,
	.open = amvl_open,
	.release = amvl_release,
	.poll = v4l2_m2m_fop_poll,
	.unlocked_ioctl = video_ioctl2,
	.mmap = v4l2_m2m_fop_mmap,
};

/* ---------- registration: called where amvenc.c registers its misc device ---------- */

static int amvl_register(void)
{
	struct video_device *vfd = &d.vfd;
	int ret;

	mutex_init(&d.vlock);
	/*
	 * With an empty name v4l2_device_register() builds one from
	 * dev->driver->name, and this platform device has no driver (NULL
	 * dereference, seen on the stick 2026-11-27).
	 */
	strscpy(d.v4l2.name, AMVL_NAME, sizeof(d.v4l2.name));
	ret = v4l2_device_register(&g.pdev->dev, &d.v4l2);
	if (ret)
		return ret;
	d.m2m = v4l2_m2m_init(&amvl_m2m_ops);
	if (IS_ERR(d.m2m)) {
		ret = PTR_ERR(d.m2m);
		goto err_v4l2;
	}
	strscpy(vfd->name, AMVL_NAME, sizeof(vfd->name));
	vfd->fops = &amvl_fops;
	vfd->ioctl_ops = &amvl_ioctl_ops;
	vfd->release = video_device_release_empty;
	vfd->lock = &d.vlock;
	vfd->v4l2_dev = &d.v4l2;
	vfd->vfl_dir = VFL_DIR_M2M;
	vfd->device_caps = V4L2_CAP_VIDEO_M2M_MPLANE | V4L2_CAP_STREAMING;
	ret = video_register_device(vfd, VFL_TYPE_VIDEO, -1);
	if (ret)
		goto err_m2m;
	d.registered = true;
	dev_info(&g.pdev->dev, "V4L2 H.264 encoder at /dev/video%d (AO sleep0 0x%08x)\n",
		 vfd->num, ao_rd(AO_RTI_GEN_PWR_SLEEP0));
	return 0;

err_m2m:
	v4l2_m2m_release(d.m2m);
err_v4l2:
	v4l2_device_unregister(&d.v4l2);
	return ret;
}

static void amvl_unregister(void)
{
	if (!d.registered)
		return;
	video_unregister_device(&d.vfd);
	v4l2_m2m_release(d.m2m);
	v4l2_device_unregister(&d.v4l2);
	d.registered = false;
}

/*
 * Refuse to let amvenc or amvjpeg load while this module is loaded. Their
 * init maps SPI 45 with irq_create_of_mapping(), gets this module's mapping
 * back, fails (amvenc: platform device "amvenc_avc" exists) and disposes the
 * mapping on its error path: this module's next frame then times out with
 * "main loop, frame done: the mailbox IRQ to the host was lost" (stick,
 * 2026-11-27). A failing MODULE_STATE_COMING notifier stops their load
 * before their init runs.
 */
static int amvl_module_notify(struct notifier_block *nb, unsigned long action, void *data)
{
	struct module *mod = data;
	char *list, *s, *name;
	bool hit = false;

	if (action != MODULE_STATE_COMING)
		return NOTIFY_DONE;
	list = kstrdup(excl_mods, GFP_KERNEL);
	for (s = list; s && (name = strsep(&s, ",")) && !hit; )
		hit = *name && !strcmp(name, mod->name);
	kfree(list);
	if (!hit)
		return NOTIFY_DONE;
	pr_warn(AMVL_NAME ": refusing to let %s load: it shares the HCODEC and its IRQ mapping (rmmod amvenc_v4l2 first)\n",
		mod->name);
	return notifier_from_errno(-EBUSY);
}

static struct notifier_block amvl_module_nb = {
	.notifier_call = amvl_module_notify,
};

static int __init amvl_init(void)
{
	char name[MODULE_NAME_LEN];
	struct device *other;
	int ret;

	/* first, so a load racing the checks below is still refused */
	ret = register_module_notifier(&amvl_module_nb);
	if (ret)
		return ret;
	ret = -EBUSY;
	if (excl_loaded(name, sizeof(name))) {
		pr_err(AMVL_NAME ": the HCODEC is taken (module %s is loaded)\n", name);
		goto err;
	}
	/*
	 * amvenc.ko registers the same platform device. Check first: if
	 * amvenc_init() ran into the name clash, its error path would
	 * dispose the IRQ mapping amvenc.ko is using.
	 */
	other = bus_find_device_by_name(&platform_bus_type, NULL, "amvenc_avc");
	if (other) {
		put_device(other);
		pr_err(AMVL_NAME ": the HCODEC is taken (amvenc_avc is registered: rmmod amvenc)\n");
		goto err;
	}
	ret = amvenc_init();
	if (!ret)
		return 0;
err:
	unregister_module_notifier(&amvl_module_nb);
	return ret;
}

static void __exit amvl_exit(void)
{
	unregister_module_notifier(&amvl_module_nb);
	amvenc_exit();
}

module_init(amvl_init);
module_exit(amvl_exit);
