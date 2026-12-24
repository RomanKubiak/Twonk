// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * amvenc: quick port of the Amlogic 3.14 "amvenc_avc" H.264 encoder driver
 * (HCODEC block) to a mainline 6.12 kernel, as an out-of-tree module, for
 * one Amlogic S905L (GXL) stick only.
 *
 * The encode logic (register programming, ucode protocol) is the vendor's
 * drivers/amlogic/amports/encoder.c, pulled in from vendor_encoder.inc with
 * as few edits as possible. This file replaces the vendor plumbing:
 *  - registers: DOS/HHI via ioremap, AO via the vdec node's syscon
 *  - clocks: DOS gate via the mainline vdec node's "dos" clock,
 *            HCODEC clock by poking HHI_VDEC_CLK_CNTL[16:26] directly
 *  - canvases: mainline meson-canvas allocator
 *  - memory: one dma_alloc_coherent() buffer (CMA) per open
 *  - firmware: request_firmware("amvenc/h264_enc_mc_gxl.bin")
 *  - IRQ: GIC SPI 45 (HCODEC mailbox 2, from the stock 3.14 dtb), mapped here
 *  - no work queue thread: each NEW_CMD ioctl runs synchronously.
 *
 * shortcut: single instance, single process; no runtime PM; the HHI clock
 * bits are written behind the clock framework's back. Good enough for a
 * stick-only hack; a real driver would get a DT node and a clk/pd provider.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/errno.h>
#include <linux/interrupt.h>
#include <linux/fs.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/platform_device.h>
#include <linux/miscdevice.h>
#include <linux/spinlock.h>
#include <linux/mutex.h>
#include <linux/poll.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>
#include <linux/clk.h>
#include <linux/regmap.h>
#include <linux/mfd/syscon.h>
#include <linux/firmware.h>
#include <linux/crc32.h>
#include <linux/io.h>
#include <linux/uaccess.h>
#include <linux/namei.h>
#include <linux/soc/amlogic/meson-canvas.h>

#include "hcodec_regs.h"
#include "dos_regs.h"
#include "amvenc_limits.h"

#define AMVENC_FW_NAME "amvenc/h264_enc_mc_gx.bin"
/*
 * Firmware experiment (FIRMWARE2.md). Defaults = the working 3.14 path.
 * fw_iface=1 adds the two host-side changes the 4.9 media_modules driver
 * makes for its newer ucode: SCRATCH_K = 0x8410 per frame, and stop +
 * restart of the AMRISC after each per-frame reset.
 */
static char *fw_name = AMVENC_FW_NAME;
module_param(fw_name, charp, 0444);
MODULE_PARM_DESC(fw_name, "ucode file under /lib/firmware");
static int fw_iface;
module_param(fw_iface, int, 0444);
MODULE_PARM_DESC(fw_iface, "0: 3.14 host interface, 1: 4.9 media_modules interface");
#define AMVENC_IOC_GET_PHYS _IOW('E', 0x0b, u32)	/* not in the vendor ABI */
#define HCODEC_GIC_SPI 45	/* "mailbox_2" in the stock dtb's amvenc_avc node */

/*
 * amvjpeg.ko (jpeg/) and amvenc_v4l2.ko (v4l2/, which compiles this file in)
 * map the same GIC SPI 45 with irq_create_of_mapping(), which has no
 * refcount: an unload, or a failed init, disposes the other module's mapping.
 * So refuse to load or open while one of them is loaded, with the same
 * /sys/module test as amvjpeg's hcodec_busy(). Our own module name is
 * skipped, so amvenc_v4l2 does not refuse itself.
 * shortcut: a check, not a lock; two insmods racing each other are not
 * covered (amvenc_v4l2's module notifier covers its own side).
 */
static const char *const amvenc_excl[] = { "amvjpeg", "amvenc_v4l2" };

static const char *amvenc_hcodec_taken(void)
{
	char p[MODULE_NAME_LEN + 16];
	struct path path;
	int i;

	for (i = 0; i < ARRAY_SIZE(amvenc_excl); i++) {
		if (!strcmp(amvenc_excl[i], KBUILD_MODNAME))
			continue;
		snprintf(p, sizeof(p), "/sys/module/%s", amvenc_excl[i]);
		if (!kern_path(p, LOOKUP_FOLLOW, &path)) {
			path_put(&path);
			return amvenc_excl[i];
		}
	}
	return NULL;
}
#define HHI_PHYS_BASE 0xc883c000

/* ---------- compat layer for the vendor code ---------- */
#define MESON_CPU_MAJOR_ID_GXBB		0x1F
#define MESON_CPU_MAJOR_ID_GXTVBB	0x20
#define MESON_CPU_MAJOR_ID_GXL		0x21
#define MESON_CPU_MAJOR_ID_GXM		0x22
#define MESON_CPU_MAJOR_ID_TXL		0x23
#define MESON_CPU_MAJOR_ID_MG9TV	0x1C
#define get_cpu_type() MESON_CPU_MAJOR_ID_GXBB	/* S905: the ODROID-C2 */

/* vendor HHI/AO register "addresses" */
#define HHI_VDEC_CLK_CNTL	0x1078
#define AO_RTI_PWR_CNTL_REG0	((0x00 << 10) | (0x04 << 2))
#define AO_RTI_GEN_PWR_SLEEP0	((0x00 << 10) | (0x3a << 2))
#define AO_RTI_GEN_PWR_ISO0	((0x00 << 10) | (0x3b << 2))

static struct {
	void __iomem *dos;
	void __iomem *hhi;
	struct regmap *ao;
	struct clk *dos_clk;
	struct meson_canvas *canvas;
	u8 canvas_idx[9];
	int ncanvas;
	int irq;
	struct platform_device *pdev;
	struct miscdevice misc;
	struct regmap *hhi_rm;	/* HHI syscon, shares CCF's lock */
	struct mutex lock;
	bool open;
	bool hw_on;
	int qp_floor;	/* lowest QP a frame may use at the configured size */
	void *buf_virt;
	dma_addr_t buf_phys;
	size_t buf_size;
	void *mc_virt;
	dma_addr_t mc_phys;
} g;

static inline u32 dos_rd(u32 reg) { return readl(g.dos + (reg << 2)); }
static inline void dos_wr(u32 reg, u32 val) { writel(val, g.dos + (reg << 2)); }
static inline u32 hhi_rd(u32 reg) { return readl(g.hhi + ((reg & 0xff) << 2)); }
static inline void hhi_wr(u32 reg, u32 val) { writel(val, g.hhi + ((reg & 0xff) << 2)); }

/*
 * HHI_VDEC_CLK_CNTL (byte offset 0x1e0) is shared with the clock
 * framework: the encoder owns the HCODEC bits [26:16], CCF owns VDEC's divider
 * / gate / mux in [15:0]. The vendor macros did a non-atomic read-modify-write
 * over a private ioremap, which can lose a concurrent CCF update of the low
 * bits. Route the encoder's updates through the HHI syscon regmap so they take
 * the same lock CCF takes. Only HHI_VDEC_CLK_CNTL is ever touched here. Falls
 * back to the ioremap RMW if the syscon is unavailable.
 */
#define HHI_VDEC_CLK_CNTL_OFF	0x1e0
static void hhi_clk_rmw(u32 mask, u32 val)
{
	if (g.hhi_rm)
		regmap_update_bits(g.hhi_rm, HHI_VDEC_CLK_CNTL_OFF, mask, val & mask);
	else
		hhi_wr(HHI_VDEC_CLK_CNTL,
		       (hhi_rd(HHI_VDEC_CLK_CNTL) & ~mask) | (val & mask));
}
static inline u32 ao_rd(u32 off)
{
	u32 v = 0;

	regmap_read(g.ao, off, &v);
	return v;
}
static inline void ao_wr(u32 off, u32 val) { regmap_write(g.ao, off, val); }
/* AO power/isolation fields shared with meson_vdec: update only our bits
 * under the AO syscon regmap lock, which meson_vdec's regmap_update_bits() also
 * takes.
 */
static inline void ao_rmw(u32 off, u32 mask, u32 val)
{
	regmap_update_bits(g.ao, off, mask, val & mask);
}

/*
 * DOS_GCLK_EN0 and DOS_GEN_CTRL0 carry VDEC and HCODEC fields. Our
 * replacement meson_vdec exports amvdec_shared_dos_lock and does its RMW of
 * those two registers under it; take the same lock here. symbol_get() is a
 * soft reference: no load-order or module dependency, and the decoder module
 * cannot unload while we hold it. With the stock meson_vdec (whole-word writes,
 * no such symbol) fall back to a private lock: that case stays unserialized
 * against the decoder, which only a replaced decoder can fix.
 */
extern spinlock_t amvdec_shared_dos_lock;
static DEFINE_SPINLOCK(enc_dos_fallback_lock);
static unsigned int shared_dos_locked, shared_dos_fallback;
module_param(shared_dos_locked, uint, 0444);
module_param(shared_dos_fallback, uint, 0444);
static void shared_dos_rmw(u32 reg, u32 mask, u32 val)
{
	spinlock_t *l = symbol_get(amvdec_shared_dos_lock);
	unsigned long flags;

	if (l)
		shared_dos_locked++;
	else
		shared_dos_fallback++;
	spin_lock_irqsave(l ? l : &enc_dos_fallback_lock, flags);
	dos_wr(reg, (dos_rd(reg) & ~mask) | (val & mask));
	spin_unlock_irqrestore(l ? l : &enc_dos_fallback_lock, flags);
	if (l)
		symbol_put(amvdec_shared_dos_lock);
}

/* Shared-register snapshot (DECODER.md phase C). Only safe once the DOS block is
 * clocked (after avc_poweron), so callers dump after the HCODEC is up. Shows
 * the four controls the VDEC decoder and HCODEC encoder share.
 */
static unsigned int shared_dump;
module_param(shared_dump, uint, 0644);
MODULE_PARM_DESC(shared_dump, "dump the 4 shared DOS/AO/HHI regs at encoder start");
static void amvenc_dump_shared(const char *when)
{
	if (!shared_dump)
		return;
	pr_info("amvenc: shared %s: DOS_GCLK_EN0=%08x DOS_GEN_CTRL0=%08x AO_PWR_ISO0=%08x HHI_VDEC_CLK_CNTL=%08x\n",
		when, dos_rd(DOS_GCLK_EN0), dos_rd(DOS_GEN_CTRL0),
		ao_rd(AO_RTI_GEN_PWR_ISO0), hhi_rd(HHI_VDEC_CLK_CNTL));
}

#define READ_HREG(r)		dos_rd(r)
#define WRITE_HREG(r, v)	dos_wr(r, v)
#define READ_VREG(r)		dos_rd(r)
#define WRITE_VREG(r, v)	dos_wr(r, v)
#define READ_HHI_REG(r)		hhi_rd(r)
/* only ever used for HHI_VDEC_CLK_CNTL; write the HCODEC fields atomically
 * under the CCF regmap lock and preserve everything else. Only [26:16]
 * (mux [26:25], gate [24], divider [22:16]); bits [31:27] are not ours (the
 * vendor macro wrote them 0), and [15:0] belong to CCF's VDEC_1 clock.
 */
#define WRITE_HHI_REG(r, v)	hhi_clk_rmw(GENMASK(26, 16), (v))
#define READ_AOREG(r)		ao_rd(r)
#define WRITE_AOREG(r, v)	ao_wr(r, v)
#define BITS_MASK(len)		((len) >= 32 ? 0xffffffffU : ((1U << (len)) - 1))
#define WRITE_VREG_BITS(r, val, start, len) \
	dos_wr(r, (dos_rd(r) & ~(BITS_MASK(len) << (start))) | \
	       (((u32)(val) & BITS_MASK(len)) << (start)))
/* via the HHI syscon regmap (only used for HHI_VDEC_CLK_CNTL) */
#define WRITE_HHI_REG_BITS(r, val, start, len) \
	hhi_clk_rmw(BITS_MASK(len) << (start), \
		    ((u32)(val) & BITS_MASK(len)) << (start))

/* vendor canvas API -> mainline meson-canvas */
#define CANVAS_ADDR_NOWRAP	MESON_CANVAS_WRAP_NONE
#define CANVAS_BLKMODE_LINEAR	MESON_CANVAS_BLKMODE_LINEAR
static int enc_canvas_base;
#define MIN_SIZE amvenc_buffspec[0].min_buffsize
#define DUMP_INFO_BYTES_PER_MB 80
#define ADJUSTED_QP_FLAG 64
static void canvas_config(u32 index, u32 addr, u32 width, u32 height,
			  u32 wrap, u32 blkmode)
{
	meson_canvas_config(g.canvas, index, addr, width, height, wrap,
			    blkmode, 0);
}

/* DOS clk81 gate ("vdec" gate in the vendor tree) */
static void amports_switch_gate(const char *name, int on)
{
	if (on)
		clk_prepare_enable(g.dos_clk);
	else
		clk_disable_unprepare(g.dos_clk);
}

#include "vendor_encoder.h"

/*
 * Register tuning experiment (TUNING.md). All defaults = vendor behaviour.
 * ovr_reg/ovr_val/ovr_mask: up to 16 HCODEC register overrides, written
 *   right before the frame start (after all vendor per-frame programming):
 *   reg = (reg & ~mask) | (val & mask); mask defaults to 0xffffffff.
 * ovr_on: 0 = every frame, 1 = P frames only (default), 2 = I frames only.
 * ovr_frame: -1 = every eligible frame, N = only frame N (0-based since open).
 * rb_frame: frame whose manifest registers are snapshotted into rb_before
 *   (just before start) and rb_after (after done). Order = rb_regs.
 */
#define NOVR 16
static uint ovr_reg[NOVR], ovr_val[NOVR], ovr_mask[NOVR];
static int n_ovr_reg, n_ovr_val, n_ovr_mask;
module_param_array(ovr_reg, uint, &n_ovr_reg, 0644);
module_param_array(ovr_val, uint, &n_ovr_val, 0644);
module_param_array(ovr_mask, uint, &n_ovr_mask, 0644);
static int ovr_on = 1, ovr_frame = -1, rb_frame = 1;
module_param(ovr_on, int, 0644);
module_param(ovr_frame, int, 0644);
module_param(rb_frame, int, 0644);
static uint rb_regs[] = {
	HCODEC_IE_WEIGHT, HCODEC_ME_WEIGHT, HCODEC_SAD_CONTROL_0, HCODEC_SAD_CONTROL_1,
	HCODEC_V4_FORCE_SKIP_CFG, HCODEC_V3_SKIP_CONTROL, HCODEC_V3_SKIP_WEIGHT,
	HCODEC_V3_L1_SKIP_MAX_SAD, HCODEC_V3_L2_SKIP_WEIGHT, HCODEC_V3_F_ZERO_CTL_0,
	HCODEC_V3_F_ZERO_CTL_1, HCODEC_ME_MV_MERGE_CTL, HCODEC_ME_STEP0_CLOSE_MV,
	HCODEC_ME_SAD_ENOUGH_01, HCODEC_ME_SAD_ENOUGH_23, HCODEC_ADV_MV_CTL0,
	HCODEC_ADV_MV_CTL1, HCODEC_HENC_SCRATCH_D, HCODEC_HENC_SCRATCH_E,
	HCODEC_QDCT_ADV_CONFIG, HCODEC_VLC_ADV_CONFIG, HCODEC_IE_CONTROL,
	HCODEC_ME_SKIP_LINE, HCODEC_ME_SAD_RANGE_INC,
	/* RC state (RE2 R3): CBR_CTL, target accumulator, region size / last bytes */
	HCODEC_HENC_SCRATCH_G, HCODEC_HENC_SCRATCH_H, HCODEC_HENC_SCRATCH_J,
	HCODEC_VLC_TOTAL_BYTES,
	/* STICK-REPORT.md: R1 idle PC x4, R2 intr mask, heartbeat counters */
	HCODEC_MPC_E, HCODEC_MPC_E, HCODEC_MPC_E, HCODEC_MPC_E,
	HCODEC_MCPU_INTR_MSK, HCODEC_HENC_SCRATCH_2, HCODEC_HENC_SCRATCH_N,
	HCODEC_ME_SUB_MERGE_CTL, HCODEC_ME_SUB_REF_MV_CTL, HCODEC_ME_SUB_ANY_WEIGHT_SAD,
	HCODEC_ME_SUB_FIX_SAD, HCODEC_ME_SUB_FIX_MIN_SAD, HCODEC_ME_SUB_SNAP_GLITCH,
	HCODEC_ME_SUB_ACT_CTL,
};
#define NRB ARRAY_SIZE(rb_regs)
static uint rb_before[NRB], rb_after[NRB];
static int n_rb = NRB, n_rb_b = NRB, n_rb_a = NRB;
module_param_array(rb_regs, uint, &n_rb, 0444);
module_param_array(rb_before, uint, &n_rb_b, 0444);
module_param_array(rb_after, uint, &n_rb_a, 0444);
static int port_frame_no;	/* frames started since open */
static uint ovr_applied;	/* frames that got overrides since open */
module_param(ovr_applied, uint, 0444);

static void port_apply_overrides(u32 cmd)
{
	int i, n = min(n_ovr_reg, n_ovr_val);
	bool is_p = cmd == ENCODER_NON_IDR, is_i = cmd == ENCODER_IDR;
	bool elig;

	if (!is_p && !is_i)
		return;
	elig = ovr_on == 0 || (ovr_on == 1 && is_p) || (ovr_on == 2 && is_i);
	if (ovr_frame >= 0 && ovr_frame != port_frame_no)
		elig = false;
	if (elig && n > 0) {
		for (i = 0; i < n; i++) {
			u32 m = i < n_ovr_mask ? ovr_mask[i] : 0xffffffff;
			u32 r = ovr_reg[i];

			/* only HCODEC registers (0x1000-0x1fff) */
			if (r < 0x1000 || r > 0x1fff)
				continue;
			dos_wr(r, (dos_rd(r) & ~m) | (ovr_val[i] & m));
		}
		ovr_applied++;
	}
	if (port_frame_no == rb_frame)
		for (i = 0; i < NRB; i++)
			rb_before[i] = dos_rd(rb_regs[i]);
}

static void port_after_frame(void)
{
	int i;

	if (port_frame_no == rb_frame)
		for (i = 0; i < NRB; i++)
			rb_after[i] = dos_rd(rb_regs[i]);
	port_frame_no++;
}

/*
 * Output buffer (HARDEN.md). The ucode cannot drain a full bitstream buffer,
 * so its size sets the lowest QP a frame may use (amvenc_limits.h). The
 * buffer sits after the vendor layout (offset min_buffsize), so every other
 * vendor offset is unchanged; the vendor's 1 MiB slot at 0xf00000 is unused.
 * test_vb_limit (test only, bytes, 0 = off): the hardware is told the buffer
 * ends after this many bytes, while the QP rule still uses bs_kib. Used to
 * force a VB-full timeout.
 */
static uint bs_kib = AMVENC_DEFAULT_BS / 1024;
module_param(bs_kib, uint, 0444);
MODULE_PARM_DESC(bs_kib, "bitstream buffer KiB (256..16384), sets the QP floor");
static uint test_vb_limit;
module_param(test_vb_limit, uint, 0644);
MODULE_PARM_DESC(test_vb_limit, "test only: hardware sees a bitstream buffer of this many bytes");
static uint timeouts;	/* encode timeouts since load */
module_param(timeouts, uint, 0444);

/* vendor code expects these */
static struct encode_manager_s encode_manager;
static s32 amvenc_loadmc(const char *p, struct encode_wq_s *wq);

/* buffers are coherent (uncached), so the vendor cache ops become no-ops */
#define dma_flush(a, b)		do { } while (0)
#define cache_flush(a, b)	do { } while (0)

#include "vendor_encoder.inc"

/*
 * Diagnostics of the stick experiments (STICK-REPORT.md), read-only:
 * fw_crc: zlib crc32 and size of the ucode file bytes loaded at the last open.
 * diag: reading it samples MPC_E 4x and MCPU_INTR_MSK live, but only while
 *   a file is open and the encoder is powered (else "off").
 */
static uint fw_crc, fw_size;
module_param(fw_crc, uint, 0444);
module_param(fw_size, uint, 0444);
static int diag_get(char *buf, const struct kernel_param *kp)
{
	int n;

	mutex_lock(&g.lock);
	if (!g.open || !g.hw_on)
		n = sysfs_emit(buf, "off\n");
	else
		n = sysfs_emit(buf, "pc 0x%x 0x%x 0x%x 0x%x intr_msk 0x%08x\n",
			       dos_rd(HCODEC_MPC_E), dos_rd(HCODEC_MPC_E),
			       dos_rd(HCODEC_MPC_E), dos_rd(HCODEC_MPC_E),
			       dos_rd(HCODEC_MCPU_INTR_MSK));
	mutex_unlock(&g.lock);
	return n;
}
static const struct kernel_param_ops diag_ops = { .get = diag_get };
module_param_cb(diag, &diag_ops, NULL, 0444);

/*
 * Timeout diagnostics (HARDEN.md, re/RE2-REPORT.md 2.2-2.3). The PC map is
 * for the stock GXL ucode (crc32 STOCK_FW_CRC); MPC_E counts words (STICK-REPORT.md R1).
 * Ranges include the branch delay slot.
 */
#define STOCK_FW_CRC 0xb43413d4
static const struct { u16 lo, hi; const char *what; } wait_map[] = {
	{   86,   88, "push one ue/se element (VLC_PUSH_ELEMENT)" },
	{  247,  263, "PPS end: VB pre-buffer flush (VLC_VB_CONTROL)" },
	{  432,  439, "picture start: top intra/MV FIFO preload (V3_TOP_LEFT_CTL)" },
	{  827,  837, "picture start: top intra/MV FIFO preload (V3_TOP_LEFT_CTL)" },
	{  881,  893, "LMEM DMA (LMEM_DMA_CTRL)" },
	{  965,  977, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1109, 1112, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1123, 1126, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1245, 1251, "last MB: VLC drain (VLC_STATUS_CTRL, VLC_ENC_PEND_CMD)" },
	{ 1264, 1267, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1303, 1324, "picture end: VB flush (VLC_VB_CONTROL)" },
	{ 1325, 1328, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1340, 1343, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1372, 1375, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1376, 1379, "DRAM write responses outstanding (WRRSP_LMEM)" },
	{ 1383, 1386, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1475, 1478, "P MB: VLC state (VLC_STATUS_CTRL)" },
	{ 1493, 1496, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1507, 1510, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1595, 1601, "last MB: VLC drain (VLC_STATUS_CTRL, VLC_ENC_PEND_CMD)" },
	{ 1611, 1613, "push one ue/se element (VLC_PUSH_ELEMENT)" },
	{ 1709, 1712, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1740, 1743, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1744, 1747, "DRAM write responses outstanding (WRRSP_LMEM)" },
	{ 1751, 1754, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 1845, 1849, "VB-full ISR: output buffer full, waits with interrupts masked (VLC_VB_CONTROL[12:11])" },
	{ 1992, 1996, "picture start: MC idle (bounded)" },
	{ 2007, 2015, "picture start: deblock idle (bounded)" },
	{ 2087, 2089, "push one ue/se element (VLC_PUSH_ELEMENT)" },
	{ 2144, 2147, "slice QP delta (QDCT_Q_STATUS)" },
	{ 2155, 2158, "read 16 MVs (VLC_INPUT_STATUS)" },
	{ 2271, 2274, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 2281, 2284, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 2347, 2350, "LMEM DMA (LMEM_DMA_CTRL)" },
	{ 2363, 2366, "LMEM DMA (LMEM_DMA_CTRL)" },
};

#define DREG(x) { #x, HCODEC_##x }
static const struct { const char *name; u32 reg; } diag_regs[] = {
	{ "ENCODER_STATUS", ENCODER_STATUS }, DREG(MPSR), DREG(CPSR), DREG(MPC_P), DREG(MPC_D), DREG(MPC_W),
	DREG(MCPU_INTR_MSK), DREG(MCPU_INTR_REQ), DREG(HENC_SCRATCH_M), DREG(HENC_SCRATCH_N),
	{ "DEBUG_REG", DEBUG_REG }, DREG(LMEM_DMA_CTRL), DREG(WRRSP_LMEM), DREG(IMEM_DMA_CTRL),
	DREG(VLC_VB_CONTROL), DREG(VLC_VB_START_PTR), DREG(VLC_VB_END_PTR), DREG(VLC_VB_WR_PTR),
	DREG(VLC_VB_SW_RD_PTR), DREG(VLC_TOTAL_BYTES), DREG(VLC_STATUS_CTRL), DREG(VLC_ENC_PEND_CMD),
	DREG(VLC_MB_INFO), DREG(VLC_INT_CONTROL), DREG(VLC_INPUT_STATUS), DREG(QDCT_STATUS_CTRL),
	DREG(QDCT_INT_STATUS), DREG(QDCT_Q_STATUS), DREG(ME_STATUS), DREG(V3_TOP_LEFT_CTL),
	DREG(MC_STATUS0), DREG(DBLK_STATUS), DREG(MCW_DBLK_WRRSP_CNT),
};
#undef DREG
#define NPC 8

/* RE2 2.3: name the state of a stuck encoder from one MPC_E sample */
static const char *wait_point(u32 pc, u32 st, u32 m, u32 mpsr)
{
	int i;

	if (!(mpsr & 1) || pc > 2603)
		return "ucode not running (MPSR bit 0 clear or PC outside the ucode)";
	/*
	 * One main-loop pass also runs rc_long_step (2300-2342, called at
	 * 2572, which jumps on to rc_short_step 2501-2528) and the throttle
	 * check apply_deferred_qdct_top_ctl (49-57, called at 2576); the
	 * forced-timeout dumps sampled all of these.
	 */
	if (pc >= 2569 || (pc >= 49 && pc <= 57) || (pc >= 2300 && pc <= 2342) ||
	    (pc >= 2501 && pc <= 2528)) {
		if (st == ENCODER_IDR || st == ENCODER_NON_IDR || st == ENCODER_SEQUENCE ||
		    st == ENCODER_PICTURE)
			return "main loop, command not taken: command interrupt (bit 2) masked or not delivered";
		if (st == ENCODER_IDR_DONE || st == ENCODER_NON_IDR_DONE ||
		    st == ENCODER_SEQUENCE_DONE || st == ENCODER_PICTURE_DONE)
			return "main loop, frame done: the mailbox IRQ to the host was lost or masked";
		if (m)
			return "main loop, QDCT command parked on the VLC throttle: VLC MB-done interrupt not arriving";
		return "main loop, waiting for a QDCT or VLC interrupt: MFDIN input, ME or QDCT stalled";
	}
	for (i = 0; i < ARRAY_SIZE(wait_map); i++)
		if (pc >= wait_map[i].lo && pc <= wait_map[i].hi)
			return wait_map[i].what;
	return "not in a known wait loop";
}

static void port_timeout_dump(struct encode_wq_s *wq, struct encode_request_s *req, long left)
{
	u32 pc[NPC], v[ARRAY_SIZE(diag_regs)], st, m, mpsr, vb_used, vb_size;
	char line[160];
	int i, j, n;

	for (i = 0; i < NPC; i++) {
		pc[i] = dos_rd(HCODEC_MPC_E);
		udelay(5);
	}
	for (i = 0; i < ARRAY_SIZE(diag_regs); i++)
		v[i] = dos_rd(diag_regs[i].reg);
	st = dos_rd(ENCODER_STATUS);
	m = dos_rd(HCODEC_HENC_SCRATCH_M);
	mpsr = dos_rd(HCODEC_MPSR);
	timeouts++;
	pr_err("amvenc: encode %s #%u: cmd %d %dx%d fmt %d qp %d left %ld frame %d\n",
	       left == 0 ? "timeout" : left < 0 ? "interrupted" : "bad status", timeouts,
	       req->cmd, wq->pic.encoder_width, wq->pic.encoder_height, req->fmt,
	       req->quant, left, port_frame_no - 1);	/* port_after_frame() already counted it */
	n = 0;
	for (i = 0; i < NPC; i++)
		n += scnprintf(line + n, sizeof(line) - n, " 0x%x", pc[i]);
	pr_err("amvenc: MPC_E x%d:%s\n", NPC, line);
	for (i = 0; i < ARRAY_SIZE(diag_regs); i += 4) {
		n = 0;
		for (j = i; j < i + 4 && j < ARRAY_SIZE(diag_regs); j++)
			n += scnprintf(line + n, sizeof(line) - n, " %s=0x%08x",
				       diag_regs[j].name, v[j]);
		pr_err("amvenc: regs%s\n", line);
	}
	vb_size = wq->mem.BitstreamEnd - wq->mem.BitstreamStart + 1;
	vb_used = dos_rd(HCODEC_VLC_VB_WR_PTR) - wq->mem.BitstreamStart;
	pr_err("amvenc: bitstream buffer %u of %u bytes written (hw limit %u), VLC_VB_CONTROL[12:11]=%u\n",
	       vb_used, vb_size, test_vb_limit && test_vb_limit < vb_size ? test_vb_limit : vb_size,
	       (dos_rd(HCODEC_VLC_VB_CONTROL) >> 11) & 3);
	/*
	 * HARDEN.md forced timeout: a full buffer leaves WR_PTR at END_PTR + 1,
	 * VLC stalls and the ucode keeps cycling its main loop (not the VB-full
	 * ISR at 1845, which RE2 expected).
	 */
	if (dos_rd(HCODEC_VLC_VB_WR_PTR) >= dos_rd(HCODEC_VLC_VB_END_PTR))
		pr_err("amvenc: cause: bitstream buffer FULL (VLC_VB_WR_PTR reached VLC_VB_END_PTR): the frame is larger than the buffer, the ucode cannot drain it and VLC stalls\n");
	if (fw_crc != STOCK_FW_CRC)
		pr_err("amvenc: ucode crc32 %08x is not the stock GXL ucode %08x: the wait map below may not apply\n",
		       fw_crc, STOCK_FW_CRC);
	for (i = 0; i < NPC; i++) {
		for (j = 0; j < i; j++)
			if (wait_point(pc[j], st, m, mpsr) == wait_point(pc[i], st, m, mpsr))
				break;
		if (j == i)
			pr_err("amvenc: wait point (PC 0x%x = %u): %s\n", pc[i], pc[i],
			       wait_point(pc[i], st, m, mpsr));
	}
}

/*
 * Error path only, before the light reset: stop the AMRISC, then wait (at
 * most 10 ms) for LMEM DMA idle and no outstanding DRAM write responses, so
 * the reset does not land on a DMA in flight (RE2 2.3, HYPOTHESIS).
 */
static void port_quiesce(void)
{
	u32 dma = 0, wr = 0;
	int us;

	dos_wr(HCODEC_MPSR, 0);
	for (us = 0; us <= 10000; us += 50) {
		dma = dos_rd(HCODEC_LMEM_DMA_CTRL);
		wr = dos_rd(HCODEC_WRRSP_LMEM);
		if (!(dma & 0x8000) && !(wr & 0xfff))
			break;
		udelay(50);
	}
	pr_err("amvenc: quiesce %s after %d us (LMEM_DMA_CTRL 0x%x WRRSP_LMEM 0x%x), light reset\n",
	       us <= 10000 ? "idle" : "NOT idle", min(us, 10000), dma, wr);
}

/* ---------- ucode loading ---------- */
#define MC_SIZE (4096 * 4)
static s32 amvenc_loadmc(const char *p, struct encode_wq_s *wq)
{
	const struct firmware *fw;
	ulong timeout;
	s32 ret;

	ret = request_firmware(&fw, fw_name, &g.pdev->dev);
	if (ret) {
		pr_err("amvenc: firmware %s not found (%d)\n", fw_name, ret);
		return ret;
	}
	/* the IMEM DMA loads 16 KB; newer blobs are padded to 24 KB with zeros */
	if (fw->size > MC_SIZE && memchr_inv(fw->data + MC_SIZE, 0, fw->size - MC_SIZE)) {
		pr_err("amvenc: %s: %zu bytes, non-zero past %d\n", fw_name, fw->size, MC_SIZE);
		release_firmware(fw);
		return -EINVAL;
	}
	memset(g.mc_virt, 0, MC_SIZE);
	memcpy(g.mc_virt, fw->data, min_t(size_t, fw->size, MC_SIZE));
	fw_crc = crc32_le(~0U, fw->data, fw->size) ^ ~0U;
	fw_size = fw->size;
	enc_pr(LOG_DEBUG, "amvenc: ucode %s (vendor name %s) %zu bytes, w0=%08x, fw_iface %d\n",
	       fw_name, p, fw->size, *(u32 *)g.mc_virt, fw_iface);
	release_firmware(fw);
	wmb();

	WRITE_HREG(HCODEC_MPSR, 0);
	WRITE_HREG(HCODEC_CPSR, 0);
	timeout = READ_HREG(HCODEC_MPSR);
	timeout = READ_HREG(HCODEC_MPSR);
	timeout = jiffies + HZ;

	WRITE_HREG(HCODEC_IMEM_DMA_ADR, (u32)g.mc_phys);
	WRITE_HREG(HCODEC_IMEM_DMA_COUNT, 0x1000);
	WRITE_HREG(HCODEC_IMEM_DMA_CTRL, (0x8000 | (7 << 16)));

	while (READ_HREG(HCODEC_IMEM_DMA_CTRL) & 0x8000) {
		if (time_before(jiffies, timeout)) {
			usleep_range(100, 200);
		} else {
			pr_err("amvenc: hcodec load mc timeout\n");
			return -EBUSY;
		}
	}
	return 0;
}

/* ---------- file operations ---------- */
static int amvenc_open(struct inode *inode, struct file *file)
{
	struct encode_wq_s *wq;
	const char *other = amvenc_hcodec_taken();

	if (other) {
		pr_err("amvenc: open refused: module %s is loaded\n", other);
		return -EBUSY;
	}
	mutex_lock(&g.lock);
	if (g.open) {
		mutex_unlock(&g.lock);
		return -EBUSY;
	}
	wq = kzalloc(sizeof(*wq), GFP_KERNEL);
	if (!wq) {
		mutex_unlock(&g.lock);
		return -ENOMEM;
	}
	memset(g.buf_virt, 0, g.buf_size);

	/* same defaults as create_encode_work_queue() */
	wq->pic.init_qppicture = 26;
	wq->pic.log2_max_frame_num = 4;
	wq->pic.log2_max_pic_order_cnt_lsb = 4;
	wq->ucode_index = UCODE_MODE_FULL;
	wq->cbr_info.block_w = 16;
	wq->cbr_info.block_h = 9;
	wq->cbr_info.long_th = CBR_LONG_THRESH;
	wq->cbr_info.start_tbl_id = START_TABLE_ID;
	wq->cbr_info.short_shift = CBR_SHORT_SHIFT;
	wq->cbr_info.long_mb_num = CBR_LONG_MB_NUM;
	init_waitqueue_head(&wq->request_complete);
	atomic_set(&wq->request_ready, 0);
	wq->mem.buf_start = (u32)g.buf_phys;
	wq->mem.buf_size = g.buf_size;
	memcpy(&wq->mem.bufspec, &amvenc_buffspec[0], sizeof(struct BuffInfo_s));
	/* port: bitstream buffer of bs_kib after the vendor layout */
	wq->mem.bufspec.bitstream.buf_start = amvenc_buffspec[0].min_buffsize;
	wq->mem.bufspec.bitstream.buf_size = bs_kib * 1024;

	encode_manager.wq_count = 1;
	port_frame_no = 0;
	ovr_applied = 0;
	g.open = true;
	file->private_data = wq;
	mutex_unlock(&g.lock);
	enc_pr(LOG_DEBUG, "amvenc: open, buffer phys 0x%x size 0x%zx\n",
	       (u32)g.buf_phys, g.buf_size);
	return 0;
}

static int amvenc_release(struct inode *inode, struct file *file)
{
	struct encode_wq_s *wq = file->private_data;

	mutex_lock(&g.lock);
	if (g.hw_on) {
		amvenc_avc_stop();
		g.hw_on = false;
	}
	kfree(wq);	/* the buffer stays: see amvenc_init() */
	encode_manager.wq_count = 0;
	g.open = false;
	mutex_unlock(&g.lock);
	enc_pr(LOG_DEBUG, "amvenc: release\n");
	return 0;
}

/* encode_process_request() from the vendor, minus the queue/CBR conversion */
static void amvenc_process(struct encode_wq_s *wq, struct encode_request_s *request)
{
	struct encode_manager_s *manager = &encode_manager;
	u32 timeout = (request->timeout == 0) ? 1 : msecs_to_jiffies(request->timeout);
	long left;

Again:
	amvenc_avc_start_cmd(wq, request);
	left = wait_event_interruptible_timeout(manager->event.hw_complete,
		((manager->encode_hw_status == ENCODER_IDR_DONE)
		|| (manager->encode_hw_status == ENCODER_NON_IDR_DONE)
		|| (manager->encode_hw_status == ENCODER_SEQUENCE_DONE)
		|| (manager->encode_hw_status == ENCODER_PICTURE_DONE)),
		timeout);

	if ((request->cmd == ENCODER_SEQUENCE) &&
	    (manager->encode_hw_status == ENCODER_SEQUENCE_DONE)) {
		wq->sps_size = READ_HREG(HCODEC_VLC_TOTAL_BYTES);
		wq->hw_status = manager->encode_hw_status;
		request->cmd = ENCODER_PICTURE;
		goto Again;
	} else if ((request->cmd == ENCODER_PICTURE) &&
		   (manager->encode_hw_status == ENCODER_PICTURE_DONE)) {
		wq->pps_size = READ_HREG(HCODEC_VLC_TOTAL_BYTES) - wq->sps_size;
		wq->hw_status = manager->encode_hw_status;
		wq->output_size = (wq->sps_size << 16) | wq->pps_size;
	} else {
		wq->hw_status = manager->encode_hw_status;
		port_after_frame();
		if ((manager->encode_hw_status == ENCODER_IDR_DONE) ||
		    (manager->encode_hw_status == ENCODER_NON_IDR_DONE)) {
			wq->output_size = READ_HREG(HCODEC_VLC_TOTAL_BYTES);
		} else {
			manager->encode_hw_status = ENCODER_ERROR;
			port_timeout_dump(wq, request, left);
			port_quiesce();
			amvenc_avc_light_reset(wq, 30);
		}
	}
	atomic_inc(&wq->request_ready);
	wake_up_interruptible(&wq->request_complete);
}

/*
 * HARDEN.md: refuse a frame outside the supported envelope before the
 * hardware starts on it. A QP below the floor could overflow the bitstream
 * buffer, which hangs the ucode (it has no drain path); an input outside the
 * encoder's own buffer would make MFDIN read arbitrary memory.
 */
static int port_check_request(struct encode_wq_s *wq, struct encode_request_s *req)
{
	const u8 *cbr = (const u8 *)g.buf_virt + wq->mem.bufspec.cbr_info.buf_start;
	const u8 *q[3] = { (const u8 *)wq->quant_tbl_i4, (const u8 *)wq->quant_tbl_i16,
			   (const u8 *)wq->quant_tbl_me };
	struct amvenc_layout l;
	int qmin = 255, i, t;
	u8 tb[96];

	if (req->cmd != ENCODER_IDR && req->cmd != ENCODER_NON_IDR)
		return 0;
	if ((req->type != LOCAL_BUFF && req->type != PHYSICAL_BUFF) || req->scale_enable ||
	    amvenc_layout(req->fmt, wq->pic.encoder_width, wq->pic.encoder_height,
			  req->type == LOCAL_BUFF, &l)) {
		pr_err_ratelimited("amvenc: unsupported input: type %d fmt %d scale %d %dx%d\n",
				   req->type, req->fmt, req->scale_enable,
				   wq->pic.encoder_width, wq->pic.encoder_height);
		return -EINVAL;
	}
	if (req->type == LOCAL_BUFF ? l.bytes > wq->mem.bufspec.dct.buf_size :
	    req->src < g.buf_phys || (u64)req->src + l.bytes > (u64)g.buf_phys + g.buf_size) {
		pr_err_ratelimited("amvenc: input 0x%x + %u bytes is outside the encoder buffer\n",
				   req->src, l.bytes);
		return -EINVAL;
	}
	/* per-MB QPs: the 16 CBR tables (96 QP bytes each) and the host QP tables */
	for (t = 0; t < 16; t++) {
		memcpy(tb, cbr + t * 128, sizeof(tb));	/* uncached: one wide copy */
		for (i = 0; i < sizeof(tb); i++)
			qmin = min_t(int, qmin, tb[i]);
	}
	for (t = 0; t < 3; t++)
		for (i = 0; i < sizeof(wq->quant_tbl_i4); i++)
			qmin = min_t(int, qmin, q[t][i]);
	if (req->quant != ADJUSTED_QP_FLAG)
		qmin = min_t(int, qmin, req->quant);
	if (qmin < g.qp_floor) {
		pr_err_ratelimited("amvenc: frame QP %d is below the floor %d for %dx%d with a %u-byte bitstream buffer: refused\n",
				   qmin, g.qp_floor, wq->pic.encoder_width,
				   wq->pic.encoder_height, wq->mem.bufspec.bitstream.buf_size);
		return -ERANGE;
	}
	return 0;
}

static long amvenc_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct encode_wq_s *wq = file->private_data;
#define MAX_ADDR_INFO_SIZE 50
	u32 addr_info[MAX_ADDR_INFO_SIZE + 4];
	u32 amrisc_cmd = 0;
	long r = 0;

	mutex_lock(&g.lock);
	switch (cmd) {
	case AMVENC_AVC_IOC_GET_ADDR:
		r = put_user(((wq->mem.ref_buf_canvas & 0xff) == ENC_CANVAS_OFFSET) ? 1 : 2,
			     (u32 __user *)arg);
		break;
	case AMVENC_AVC_IOC_INPUT_UPDATE:
		break;
	case AMVENC_AVC_IOC_NEW_CMD:
		if (!g.hw_on) {
			r = -EINVAL;
			break;
		}
		if (copy_from_user(addr_info, (void __user *)arg,
				   MAX_ADDR_INFO_SIZE * sizeof(u32))) {
			r = -EFAULT;
			break;
		}
		if (convert_request(wq, addr_info)) {
			r = -EINVAL;
			break;
		}
		r = port_check_request(wq, &wq->request);
		if (r)
			break;
		wq->request.parent = wq;
		wq->hw_status = 0;
		wq->output_size = 0;
		amvenc_process(wq, &wq->request);
		break;
	case AMVENC_AVC_IOC_GET_STAGE:
		r = put_user(wq->hw_status, (u32 __user *)arg);
		break;
	case AMVENC_AVC_IOC_GET_OUTPUT_SIZE:
		addr_info[0] = wq->output_size;
		addr_info[1] = wq->me_weight;
		addr_info[2] = wq->i4_weight;
		addr_info[3] = wq->i16_weight;
		if (copy_to_user((void __user *)arg, addr_info, 4 * sizeof(u32)))
			r = -EFAULT;
		break;
	case AMVENC_AVC_IOC_CONFIG_INIT:
		if (copy_from_user(addr_info, (void __user *)arg,
				   MAX_ADDR_INFO_SIZE * sizeof(u32))) {
			r = -EFAULT;
			break;
		}
		if (g.hw_on) {
			r = -EBUSY;
			break;
		}
		wq->ucode_index = UCODE_MODE_FULL;
		if (addr_info[2] > wq->mem.bufspec.max_width ||
		    addr_info[3] > wq->mem.bufspec.max_height ||
		    addr_info[2] < 16 || addr_info[3] < 16) {
			r = -EINVAL;
			break;
		}
		wq->pic.encoder_width = addr_info[2];
		wq->pic.encoder_height = addr_info[3];
		/* rows per slice: 0 or >= MB height = one slice per picture */
		wq->pic.rows_per_slice = addr_info[1];
		if (!addr_info[1] || addr_info[1] > (addr_info[3] + 15) >> 4)
			wq->pic.rows_per_slice = (addr_info[3] + 15) >> 4;
		g.qp_floor = amvenc_min_qp(addr_info[2], addr_info[3],
					   wq->mem.bufspec.bitstream.buf_size);
		if (g.qp_floor > 51) {
			pr_err("amvenc: %ux%u: no QP keeps a frame inside the %u-byte bitstream buffer\n",
			       addr_info[2], addr_info[3], wq->mem.bufspec.bitstream.buf_size);
			r = -ERANGE;
			break;
		}
		if (wq->pic.encoder_width * wq->pic.encoder_height >= 1280 * 720)
			clock_level = 6;
		else
			clock_level = 5;
		avc_buffspec_init(wq);
		/* vendor did this lazily in its monitor thread */
		encode_manager.ucode_index = wq->ucode_index;
		r = amvenc_avc_start(wq, clock_level);
		if (r) {
			amvenc_avc_stop();
			break;
		}
		g.hw_on = true;
		addr_info[1] = wq->mem.bufspec.dct.buf_start;
		addr_info[2] = wq->mem.bufspec.dct.buf_size;
		addr_info[3] = wq->mem.bufspec.bitstream.buf_start;
		addr_info[4] = wq->mem.bufspec.bitstream.buf_size;
		addr_info[5] = wq->mem.bufspec.scale_buff.buf_start;
		addr_info[6] = wq->mem.bufspec.scale_buff.buf_size;
		addr_info[7] = wq->mem.bufspec.dump_info.buf_start;
		addr_info[8] = wq->mem.bufspec.dump_info.buf_size;
		addr_info[9] = wq->mem.bufspec.cbr_info.buf_start;
		addr_info[10] = wq->mem.bufspec.cbr_info.buf_size;
		if (copy_to_user((void __user *)arg, addr_info, 11 * sizeof(u32)))
			r = -EFAULT;
		break;
	case AMVENC_AVC_IOC_FLUSH_CACHE:
	case AMVENC_AVC_IOC_FLUSH_DMA:
		break;	/* coherent buffer */
	case AMVENC_AVC_IOC_GET_BUFFINFO:
		r = put_user(wq->mem.buf_size, (u32 __user *)arg);
		break;
	case AMVENC_AVC_IOC_GET_DEVINFO:
		if (copy_to_user((void __user *)arg, AMVENC_DEVINFO_GXTVBB,
				 strlen(AMVENC_DEVINFO_GXTVBB)))
			r = -EFAULT;
		break;
	case AMVENC_AVC_IOC_SUBMIT:
		if (get_user(amrisc_cmd, (u32 __user *)arg)) {
			r = -EFAULT;
			break;
		}
		if (amrisc_cmd == ENCODER_IDR) {
			wq->pic.idr_pic_id++;
			if (wq->pic.idr_pic_id > 65535)
				wq->pic.idr_pic_id = 0;
			wq->pic.pic_order_cnt_lsb = 2;
			wq->pic.frame_number = 1;
		} else if (amrisc_cmd == ENCODER_NON_IDR) {
			wq->pic.frame_number++;
			wq->pic.pic_order_cnt_lsb += 2;
			if (wq->pic.frame_number > 65535)
				wq->pic.frame_number = 0;
		}
		amrisc_cmd = wq->mem.dblk_buf_canvas;
		wq->mem.dblk_buf_canvas = wq->mem.ref_buf_canvas;
		wq->mem.ref_buf_canvas = amrisc_cmd;
		break;
	case AMVENC_IOC_GET_PHYS:
		/* port addition: bus address of the mmap()ed buffer, so userspace
		 * can pass PHYSICAL_BUFF inputs and double-buffer frames */
		r = put_user((u32)g.buf_phys, (u32 __user *)arg);
		break;
	case AMVENC_AVC_IOC_MAX_INSTANCE:
		r = put_user(1, (u32 __user *)arg);
		break;
	default:
		r = -ENOTTY;
		break;
	}
	mutex_unlock(&g.lock);
	return r;
}

static int amvenc_mmap(struct file *file, struct vm_area_struct *vma)
{
	size_t size = vma->vm_end - vma->vm_start;

	if (!g.buf_virt || vma->vm_pgoff || size > g.buf_size)
		return -EINVAL;
	return dma_mmap_coherent(&g.pdev->dev, vma, g.buf_virt, g.buf_phys, size);
}

static __poll_t amvenc_poll(struct file *file, poll_table *wait)
{
	struct encode_wq_s *wq = file->private_data;

	poll_wait(file, &wq->request_complete, wait);
	if (atomic_read(&wq->request_ready)) {
		atomic_dec(&wq->request_ready);
		return EPOLLIN | EPOLLRDNORM;
	}
	return 0;
}

static const struct file_operations amvenc_fops = {
	.owner = THIS_MODULE,
	.open = amvenc_open,
	.release = amvenc_release,
	.unlocked_ioctl = amvenc_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
	.mmap = amvenc_mmap,
	.poll = amvenc_poll,
};

/* ---------- module init ---------- */
static int amvenc_get_canvases(void)
{
	u8 idx[32];
	int n = 0, i, run, start = -1, ret = 0;

	/* the vendor code wants 9 consecutive canvas indices */
	while (n < 32) {
		ret = meson_canvas_alloc(g.canvas, &idx[n]);
		if (ret)
			break;
		n++;
		for (run = 1, i = n - 1; i > 0 && idx[i] == idx[i - 1] + 1; i--)
			run++;
		if (run >= 9) {
			start = idx[n - 9];
			break;
		}
	}
	for (i = 0; i < n; i++) {
		if (start >= 0 && idx[i] >= start && idx[i] < start + 9)
			continue;
		meson_canvas_free(g.canvas, idx[i]);
	}
	if (start < 0)
		return ret ? ret : -ENOSPC;
	for (i = 0; i < 9; i++)
		g.canvas_idx[i] = start + i;
	g.ncanvas = 9;
	enc_canvas_base = start;
	return 0;
}

static int __init amvenc_init(void)
{
	struct device_node *vdec_np, *gic;
	struct of_phandle_args oirq = {};
	struct resource res;
	struct device *tmp;
	const char *other;
	int ret;

	/* first: nothing may be touched while another HCODEC module is loaded */
	other = amvenc_hcodec_taken();
	if (other) {
		pr_err("amvenc: the HCODEC is taken (module %s is loaded)\n", other);
		return -EBUSY;
	}
	if (bs_kib < 256 || bs_kib > 16384) {
		pr_err("amvenc: bs_kib %u outside 256..16384\n", bs_kib);
		return -EINVAL;
	}
	mutex_init(&g.lock);
	init_waitqueue_head(&encode_manager.event.hw_complete);
	encode_manager.irq_num = -1;
	InitEncodeWeight();
	/* encode_start_monitor() tweaks for >= GXTVBB */
	y_tnr_mot2alp_nrm_gain = 216;
	y_tnr_mot2alp_dis_gain = 144;
	c_tnr_mot2alp_nrm_gain = 216;
	c_tnr_mot2alp_dis_gain = 144;

	vdec_np = of_find_compatible_node(NULL, NULL, "amlogic,gxbb-vdec");
	if (!vdec_np) {
		pr_err("amvenc: no amlogic,gxbb-vdec node\n");
		return -ENODEV;
	}
	ret = of_address_to_resource(vdec_np, 0, &res);
	if (ret)
		goto put_np;
	if (res.start != 0xc8820000) {
		pr_err("amvenc: unexpected DOS base %pR\n", &res);
		ret = -ENODEV;
		goto put_np;
	}
	g.dos = ioremap(res.start, resource_size(&res));
	g.hhi = ioremap(HHI_PHYS_BASE, 0x400);
	if (!g.dos || !g.hhi) {
		ret = -ENOMEM;
		goto unmap;
	}
	g.ao = syscon_regmap_lookup_by_phandle(vdec_np, "amlogic,ao-sysctrl");
	if (IS_ERR(g.ao)) {
		ret = PTR_ERR(g.ao);
		goto unmap;
	}
	/* HHI syscon regmap for atomic HHI_VDEC_CLK_CNTL updates shared
	 * with the clock framework. Optional: fall back to the ioremap RMW.
	 */
	g.hhi_rm = syscon_regmap_lookup_by_compatible("amlogic,meson-gx-hhi-sysctrl");
	if (IS_ERR(g.hhi_rm)) {
		pr_warn("amvenc: no HHI syscon (%ld), using ioremap RMW\n",
			PTR_ERR(g.hhi_rm));
		g.hhi_rm = NULL;
	}
	g.dos_clk = of_clk_get_by_name(vdec_np, "dos");
	if (IS_ERR(g.dos_clk)) {
		ret = PTR_ERR(g.dos_clk);
		goto unmap;
	}
	tmp = kzalloc(sizeof(*tmp), GFP_KERNEL);
	if (!tmp) {
		ret = -ENOMEM;
		goto put_clk;
	}
	tmp->of_node = vdec_np;	/* meson_canvas_get() only reads of_node */
	g.canvas = meson_canvas_get(tmp);
	kfree(tmp);
	if (IS_ERR(g.canvas)) {
		ret = PTR_ERR(g.canvas);
		goto put_clk;
	}
	ret = amvenc_get_canvases();
	if (ret) {
		pr_err("amvenc: cannot get 9 consecutive canvases (%d)\n", ret);
		goto put_clk;
	}

	gic = of_find_compatible_node(NULL, NULL, "arm,gic-400");
	if (!gic) {
		ret = -ENODEV;
		goto free_canvas;
	}
	oirq.np = gic;
	oirq.args_count = 3;
	oirq.args[0] = 0;	/* GIC_SPI */
	oirq.args[1] = HCODEC_GIC_SPI;
	oirq.args[2] = IRQ_TYPE_EDGE_RISING;
	g.irq = irq_create_of_mapping(&oirq);
	of_node_put(gic);
	if (!g.irq) {
		ret = -EINVAL;
		goto free_canvas;
	}
	encode_manager.irq_num = g.irq;

	g.pdev = platform_device_register_full(&(struct platform_device_info){
		.name = "amvenc_avc",
		.id = PLATFORM_DEVID_NONE,
		.dma_mask = DMA_BIT_MASK(32),
	});
	if (IS_ERR(g.pdev)) {
		ret = PTR_ERR(g.pdev);
		goto dispose_irq;
	}
	encode_manager.this_pdev = g.pdev;
	g.mc_virt = dma_alloc_coherent(&g.pdev->dev, MC_SIZE, &g.mc_phys, GFP_KERNEL);
	if (!g.mc_virt) {
		ret = -ENOMEM;
		goto unreg_pdev;
	}

	/*
	 * twonk: the frame buffer is taken once, here, and kept. Taken at each open
	 * (as it was) it fails once the page cache has filled the CMA area.
	 */
	g.buf_size = amvenc_buffspec[0].min_buffsize + (size_t)bs_kib * 1024;
	g.buf_virt = dma_alloc_coherent(&g.pdev->dev, g.buf_size, &g.buf_phys, GFP_KERNEL);
	if (!g.buf_virt) {
		pr_err("amvenc: cannot allocate %zu bytes of DMA memory\n", g.buf_size);
		ret = -ENOMEM;
		goto free_mc;
	}

	g.misc.minor = MISC_DYNAMIC_MINOR;
	g.misc.name = "amvenc_avc";
	g.misc.fops = &amvenc_fops;
	g.misc.mode = 0660;
	ret = misc_register(&g.misc);
	if (ret)
		goto free_buf;

	pr_info("amvenc: ready, /dev/amvenc_avc, irq %d (SPI %d), canvases %d..%d, HHI_VDEC_CLK_CNTL=0x%08x\n",
		g.irq, HCODEC_GIC_SPI, enc_canvas_base, enc_canvas_base + 8,
		hhi_rd(HHI_VDEC_CLK_CNTL));
	of_node_put(vdec_np);
	return 0;

free_buf:
	dma_free_coherent(&g.pdev->dev, g.buf_size, g.buf_virt, g.buf_phys);
free_mc:
	dma_free_coherent(&g.pdev->dev, MC_SIZE, g.mc_virt, g.mc_phys);
unreg_pdev:
	platform_device_unregister(g.pdev);
dispose_irq:
	irq_dispose_mapping(g.irq);
free_canvas:
	for (ret = 0; ret < g.ncanvas; ret++)
		meson_canvas_free(g.canvas, g.canvas_idx[ret]);
	ret = -ENODEV;
put_clk:
	clk_put(g.dos_clk);
unmap:
	if (g.dos)
		iounmap(g.dos);
	if (g.hhi)
		iounmap(g.hhi);
put_np:
	of_node_put(vdec_np);
	return ret;
}

static void __exit amvenc_exit(void)
{
	int i;

	misc_deregister(&g.misc);
	dma_free_coherent(&g.pdev->dev, g.buf_size, g.buf_virt, g.buf_phys);
	dma_free_coherent(&g.pdev->dev, MC_SIZE, g.mc_virt, g.mc_phys);
	platform_device_unregister(g.pdev);
	irq_dispose_mapping(g.irq);
	for (i = 0; i < g.ncanvas; i++)
		meson_canvas_free(g.canvas, g.canvas_idx[i]);
	clk_put(g.dos_clk);
	iounmap(g.dos);
	iounmap(g.hhi);
}

module_init(amvenc_init);
module_exit(amvenc_exit);
MODULE_DESCRIPTION("Amlogic GXL HCODEC H.264 encoder (vendor amvenc_avc port, stick hack)");
MODULE_LICENSE("GPL");
MODULE_FIRMWARE(AMVENC_FW_NAME);
