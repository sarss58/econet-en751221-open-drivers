// SPDX-License-Identifier: GPL-2.0
/*
 * dmt_open_main.c - EcoNet EN751221 VDSL2/ADSL2+ DMT acik kaynak cekirdek surucusu
 *
 * OpenWrt / Linux upstream hedefi: %100 GPL-2.0, sifir kapali blob bagimliligi.
 * Varsayilan calisma modu:
 *   allow_hw_write=0 (tamamen salt okunur)
 *   use_dt=0         (mevcut ecnt-dmt-612 ile DT cakismasi olmaz)
 *
 * debugfs arayuzu:
 *   /sys/kernel/debug/econet_dmt_open/regs          - SCU, PLL, DMT Sys/Diag/RxTPSTC
 *   /sys/kernel/debug/econet_dmt_open/afe_bridge    - dahili AFE kopru (0x1400..0x14f0)
 *   /sys/kernel/debug/econet_dmt_open/ghs_selftest  - G.994.1 bellek ici oz-test
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/interrupt.h>
#include <linux/atomic.h>
#include <linux/uaccess.h>
#include <linux/kthread.h>
#include <linux/wait.h>
#include <linux/delay.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>

#include "dmt_regs.h"
#include "econet_dmt_hal.h"
#include "econet_dmt_afe.h"
#include "econet_dmt_ghs.h"
#include "econet_dmt_ghs_hw.h"
#include "econet_dmt_vdsl2.h"
#include "econet_dmt_vdsl_hw.h"
#include "econet_dmt_compat.h"

static bool allow_hw_write;
module_param(allow_hw_write, bool, 0444);
MODULE_PARM_DESC(allow_hw_write,
		 "M2 testleri icin donanim yazmaya izin ver (varsayilan: 0 = salt okunur)");

static bool use_dt;
module_param(use_dt, bool, 0444);
MODULE_PARM_DESC(use_dt,
		 "Device Tree platform_driver baglanmasini ac (varsayilan: 0)");

static struct ecnt_dmt_hw g_hw;
static struct dentry *g_dbg_dir;
static bool g_dt_registered;
static int g_irq_num = -1;
static atomic_t g_irq_count = ATOMIC_INIT(0);
static atomic_t g_irq_last_sts = ATOMIC_INIT(0);
static atomic_t g_irq_first_sym = ATOMIC_INIT(-1);
static atomic_t g_irq_last_sym = ATOMIC_INIT(0);
static atomic_t g_irq_disabled_state = ATOMIC_INIT(0);

static void ecnt_irq_disable_once(int irq)
{
	if (irq > 0 && atomic_cmpxchg(&g_irq_disabled_state, 0, 1) == 0)
		disable_irq_nosync(irq);
}

static void ecnt_irq_enable_once(int irq)
{
	if (irq > 0 && atomic_cmpxchg(&g_irq_disabled_state, 1, 0) == 1)
		enable_irq(irq);
}
static u32 g_last_afe_addr;
static u32 g_last_afe_val;
static int g_last_afe_rc = -ENODATA;

/* M4.2: Top-half (IRQ 19) -> bottom-half (ecnt-dmtd kthread) */
static DECLARE_WAIT_QUEUE_HEAD(g_dmtd_wq);
static struct task_struct *g_dmtd_task;
static atomic_t g_pending_irqs = ATOMIC_INIT(0);
static atomic_t g_dmtd_wakeups = ATOMIC_INIT(0);
static atomic_t g_dmtd_events = ATOMIC_INIT(0);
static struct ecnt_abist_report g_last_abist;
static u32 g_ghs_cap_ram_mode3[ECNT_GHS_CAPTURE_SAMPLES];
static u32 g_ghs_cap_ram[ECNT_GHS_CAPTURE_SAMPLES];
static u32 g_ghs_cap_diag[22];
static struct ecnt_ghs_rx_sample g_ghs_dpsk_trace[ECNT_GHS_DPSK_SAMPLES];
static u32 g_ghs_cap_feq4c;
static u32 g_ghs_cap_sym_before;
static u32 g_ghs_cap_sym_mid;
static u32 g_ghs_cap_sym_after;
static u16 g_ghs_cap_tones[3];
static bool g_ghs_cap_valid;
static int ecnt_run_ghs_live_capture(u16 t0, u16 t1, u16 t2);

/* M9.0/M24: Jitter'siz IRQ 19 tabanli kesintisiz DPSK toplayici (8192 ornek = 2.048s @ IntPeriod=0) */
#define ECNT_IRQ_DPSK_CAP	32768U
static u8 g_irq_dpsk_ring[ECNT_IRQ_DPSK_CAP];
static u16 g_irq_dpsk_sym[ECNT_IRQ_DPSK_CAP];
static atomic_t g_irq_dpsk_count = ATOMIC_INIT(0);
static atomic_t g_irq_dpsk_drops = ATOMIC_INIT(0);
static int g_irq_dpsk_last_sym = -1;
static bool g_irq_dpsk_armed;
static bool g_irq_use_stock_ack;
static int g_irq_limit = 200;
static u8 g_ghs_pll_fmt = 3;

/* M24: Gercek zamanli IRQ-19 G.994.1 R-TONE1 -> C-GALF1(0x81) -> R-FLAG1(0x7e) -> CL alicisi */
static bool g_irq_ghs_active;
static u8 g_irq_ghs_phase;       /* 0=kapali, 1=R-TONE1(0x81 bekle), 2=R-FLAG1(0x7e bas + CL oku) */
static u8 g_irq_ghs_mode;        /* s1[21283]: 1=A43(m1), 0=B43/V43(m0) */
static bool g_irq_ghs_tx_pg;
static bool g_irq_ghs_sym_pg;
static int g_irq_ghs_galf_idx = -1;
static int g_irq_ghs_fcs_idx = -1;
static u32 g_irq_ghs_flag_tx;
static u8 g_irq_ghs_tx_buf[128];
static u16 g_irq_ghs_tx_len;
static u16 g_irq_ghs_tx_pos;
static u8 g_irq_ghs_mr_buf[16];
static u16 g_irq_ghs_mr_len;
static u8 g_irq_ghs_ack1_buf[16];
static u16 g_irq_ghs_ack1_len;
static u8 g_irq_ghs_ack2_buf[16];
static u16 g_irq_ghs_ack2_len;
static int g_irq_ghs_done_idx = -1;
static int g_irq_ghs_galf2_idx = -1;
static u32 g_irq_ghs_mr_tx;
static u32 g_irq_ghs_ack1_tx;
static u32 g_irq_ghs_ack2_tx;
static u32 g_irq_ghs_galf2_seen;
static bool g_irq_ghs_fast_handoff;

/* M34: 4000 Hz IRQ-19 VDSL2 SOC RX (0x0c20/0x0c24) sembol bazli yakalayici */
#define ECNT_VDSL_SOC_CAP 4096U
static volatile bool g_irq_vdsl_soc_armed;
static volatile bool g_irq_vdsl_ring_mode;
static atomic_t g_irq_vdsl_soc_count = ATOMIC_INIT(0);
static int g_irq_vdsl_soc_last_sym = -1;
static u32 g_irq_vdsl_soc_c20[ECNT_VDSL_SOC_CAP];
static u32 g_irq_vdsl_soc_c24[ECNT_VDSL_SOC_CAP];
static u16 g_irq_vdsl_soc_sym[ECNT_VDSL_SOC_CAP];
/* M35b: Uzun sureli (6 s) non-idle / non-90deg / neq4 tetikleyicili izleme */
#define ECNT_VDSL_EV_CAP 128U
static volatile bool g_irq_vdsl_watch_mode;
static u32 g_irq_vdsl_ev_c20[ECNT_VDSL_EV_CAP];
static u32 g_irq_vdsl_ev_c24[ECNT_VDSL_EV_CAP];
static u32 g_irq_vdsl_ev_idx[ECNT_VDSL_EV_CAP];
static u16 g_irq_vdsl_ev_sym[ECNT_VDSL_EV_CAP];
static atomic_t g_irq_vdsl_ev_cnt = ATOMIC_INIT(0);
static u32 g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90;
static u32 g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg;
static u32 g_irq_vdsl_w_prev;
static u32 g_irq_vdsl_bhist[256];
static u32 g_irq_vdsl_rvb_or;
static u32 g_irq_vdsl_rvb_low1_cnt;
static u32 g_irq_vdsl_c20_b0_uniq;
static struct ecnt_ghs_stock_dpsk_rx g_irq_ghs_dpsk;
static struct ecnt_ghs_octet_hdlc_rx g_irq_ghs_hdlc;

/* M14.0: EN751221 INTC dmt20 (hwirq 19) icin hafif 160 us hrtimer kick */
static struct hrtimer g_dmt_kick_timer;
static bool g_dmt_kick_on;

static enum hrtimer_restart ecnt_dmt_kick_fn(struct hrtimer *t)
{
	if (!READ_ONCE(g_dmt_kick_on))
		return HRTIMER_NORESTART;
	hrtimer_forward_now(t, ns_to_ktime(160000ULL));
	return HRTIMER_RESTART;
}

static void ecnt_dmt_kick_set(bool on)
{
	if (on) {
		if (!READ_ONCE(g_dmt_kick_on)) {
			WRITE_ONCE(g_dmt_kick_on, true);
			hrtimer_start(&g_dmt_kick_timer,
				      ns_to_ktime(160000ULL),
				      HRTIMER_MODE_REL_PINNED);
		}
	} else {
		if (READ_ONCE(g_dmt_kick_on)) {
			WRITE_ONCE(g_dmt_kick_on, false);
			hrtimer_cancel(&g_dmt_kick_timer);
		}
	}
}

static int ecnt_dmt_open_regs_show(struct seq_file *m, void *v)
{
	struct ecnt_dmt_snapshot s;

	ecnt_hal_read_snapshot(&g_hw, &s);

	seq_printf(m, "=== EcoNet EN751221 DMT Open Driver (mode: %s, dt: %s) ===\n",
		   g_hw.allow_hw_write ? "M2-WRITE-ENABLED" : "M1-READ-ONLY",
		   g_dt_registered ? "bound" : "disabled");

	seq_printf(m, "\n[SCU @ 0x%08lx]\n", ECNT_SCU_PHYS_BASE);
	seq_printf(m, "  RST_CTRL1   (+0x0034): 0x%08x\n", s.scu_rst_ctrl1);
	seq_printf(m, "  DMT_BANK    (+0x0084): 0x%08x  (rst=%u)\n",
		   s.scu_dmt_bank, s.scu_dmt_bank & ECNT_SCU_DMT_BANK_RST ? 1 : 0);
	seq_printf(m, "  STRAP_XTL   (+0x008c): 0x%08x  (xtl_src=%u)\n",
		   s.scu_strap_xtl,
		   (s.scu_strap_xtl >> ECNT_SCU_XTL_SHIFT) & ECNT_SCU_XTL_MASK);
	seq_printf(m, "  AFE_CTRL    (+0x0860): 0x%08x  (en=%u, mode=%u)\n",
		   s.scu_afe_ctrl,
		   (s.scu_afe_ctrl & ECNT_SCU_AFE_CTRL_EN) ? 1 : 0,
		   (s.scu_afe_ctrl & ECNT_SCU_AFE_CTRL_MODE) ? 1 : 0);

	seq_printf(m, "\n[PLL @ 0x%08lx]\n", ECNT_PLL_PHYS_BASE);
	seq_printf(m, "  ULJ_CTRL    (+0x012c): 0x%08x  (ulj_mode=%u)\n",
		   s.pll_ulj_ctrl, (s.pll_ulj_ctrl & ECNT_PLL_ULJ_MODE) ? 1 : 0);
	seq_printf(m, "  FNPLL_STS   (+0x0130): 0x%08x  (pwr_on_done=%u)\n",
		   s.pll_fnpll_sts,
		   (s.pll_fnpll_sts & ECNT_PLL_FNPLL_PWR_DONE) ? 1 : 0);

	seq_printf(m, "\n[CHIP/AFE INFO @ 0x%08lx]\n", ECNT_CHIP_INFO_PHYS_BASE);
	seq_printf(m, "  REG_214     (0x1fbf8214): 0x%08x  (bit6=%u)\n",
		   s.chip_214, (s.chip_214 & BIT(6)) ? 1 : 0);
	seq_printf(m, "  REG_218     (0x1fbf8218): 0x%08x  (bit2=%u)\n",
		   s.chip_218, (s.chip_218 & BIT(2)) ? 1 : 0);

	seq_printf(m, "\n[DMT @ 0x%08lx]\n", ECNT_DMT_PHYS_BASE);
	seq_printf(m, "  AFE_CMD_STS (+0x0814): 0x%08x  (rd_done=%u, wr_done=%u)\n",
		   s.afe_cmd_sts,
		   (s.afe_cmd_sts & ECNT_DMT_AFE_CMD_RD_DONE) ? 1 : 0,
		   (s.afe_cmd_sts & ECNT_DMT_AFE_CMD_WR_DONE) ? 1 : 0);
	seq_printf(m, "  AFE_RDATA   (+0x0818): 0x%08x\n", s.afe_cmd_rdata);
	seq_printf(m, "  AFE_MAX_VAL (+0x0808): 0x%08x  (RO HwAfeGetMaxValue)\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AFE_CLK_CFG));
	seq_printf(m, "  AFE_DIRPAGE (+0x0840): 0x%08x\n", s.afe_cmd_dir_page);
	seq_printf(m, "  SYS_VERSION (+0x0000): 0x%08x  (b0=0x%02x, b12=0x%04x, b3=0x%02x)\n",
		   s.sys_version, (s.sys_version >> 24) & 0xff,
		   (s.sys_version >> 8) & 0xffff, s.sys_version & 0xff);
	seq_printf(m, "  SYS_INT_STS (+0x0004): 0x%08x  (low6=0x%02x)\n",
		   s.sys_int_sts, s.sys_int_sts & ECNT_DMT_SYS_INT_MASK6);
	seq_printf(m, "  SYS_MODE    (+0x0014): 0x%08x  (xdsl=0x%02x)\n",
		   s.sys_mode, s.sys_mode & 0xff);
	seq_printf(m, "  SYS_FFT     (+0x0018): 0x%08x  (rx_fft=0x%02x, tx_ifft=0x%02x)\n",
		   s.sys_fft, (s.sys_fft >> 16) & 0xff, s.sys_fft & 0xff);
	seq_printf(m, "  SYS_ABIST   (+0x00b0): 0x%08x  (status=0x%02x)\n",
		   s.sys_abist, s.sys_abist & 0xff);
	seq_printf(m, "  DIAG_RX_SYM (+0x0c34): 0x%08x  (sym=%u, superframe=%u)\n",
		   s.diag_rx_sym,
		   s.diag_rx_sym & ECNT_DMT_DIAG_SYM_MASK,
		   (s.diag_rx_sym >> ECNT_DMT_DIAG_SF_SHIFT) & ECNT_DMT_DIAG_SF_MASK);
	seq_printf(m, "  RXTPSTC_MOD (+0x1080): 0x%08x  (mode=%u, slt=%u)\n",
		   s.rxtpstc_mode, s.rxtpstc_mode & 0x3,
		   (s.rxtpstc_mode >> 30) & 0x3);
	seq_printf(m, "  RXTPSTC_STS (+0x1088): 0x%08x  (ptm0=%u, ptm1=%u, atm0=%u, atm1=%u)\n",
		   s.rxtpstc_state,
		   (s.rxtpstc_state >> 6) & 0x3,
		   (s.rxtpstc_state >> 22) & 0x3,
		   s.rxtpstc_state & 0xf,
		   (s.rxtpstc_state >> 16) & 0xf);
	seq_printf(m, "  ATM_ALL     (+0x1094): %u\n", s.atm_all);
	seq_printf(m, "  ATM_USR     (+0x1098): %u\n", s.atm_usr);
	seq_printf(m, "  ATM_HEC     (+0x109c): %u\n", s.atm_hec);
	seq_printf(m, "  SYMGEN_FREE (+0x051a): %u B\n",
		   ecnt_hal_symgen_free_size(&g_hw));
	seq_printf(m, "\n[M2 RUNTIME]\n");
	seq_printf(m, "  IRQ_NUM     : %d (count=%d, last_sts=0x%02x, sym=%d->%d, brk=%d)\n",
		   g_irq_num, atomic_read(&g_irq_count),
		   atomic_read(&g_irq_last_sts) & 0xff,
		   atomic_read(&g_irq_first_sym),
		   atomic_read(&g_irq_last_sym),
		   atomic_read(&g_irq_disabled_state) != 0);
	seq_printf(m, "  TICK_CNT    (+0x0058): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_SYS_TICK_CNT));
	seq_printf(m, "  LAST_AFE_RD : addr=0x%02x val=0x%08x rc=%d\n",
		   g_last_afe_addr, g_last_afe_val, g_last_afe_rc);
	seq_printf(m, "\n[M4.1 ABIST / LOOPBACK]\n");
	seq_printf(m, "  LOOPBACK    (+0x0033): 0x%02x\n",
		   ioread8(g_hw.dmt_base + ECNT_DMT_SYS_LOOPBACK));
	seq_printf(m, "  ABIST_STS   (+0x00b3): 0x%02x  rpt=(0x%08x, 0x%08x, 0x%08x)\n",
		   g_last_abist.status, g_last_abist.rpt0,
		   g_last_abist.rpt1, g_last_abist.rpt2);
	seq_printf(m, "\n[M4.2 KTHREAD ecnt-dmtd]\n");
	seq_printf(m, "  WAKEUPS     : %d (events_handled=%d, pending=%d)\n",
		   atomic_read(&g_dmtd_wakeups),
		   atomic_read(&g_dmtd_events),
		   atomic_read(&g_pending_irqs));
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_regs);

static int ecnt_dmt_open_afe_bridge_show(struct seq_file *m, void *v)
{
	u8 i;

	seq_puts(m, "=== DMT Dahili AFE Kopru (page=0x10, SALT OKUNUR) ===\n");
	for (i = 0; i < ECNT_DMT_AFE_BRIDGE_SLOTS; i++) {
		u32 off = ECNT_DMT_AFE_BRIDGE_BASE + (i * ECNT_DMT_AFE_BRIDGE_STRIDE);

		seq_printf(m, "  slot[%2u] (+0x%04x): 0x%08x\n",
			   i, off, ecnt_hal_read_afe_bridge(&g_hw, i));
	}
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_afe_bridge);

static int ecnt_dmt_open_ghs_selftest_show(struct seq_file *m, void *v)
{
	struct ecnt_ghs_ctx ctx;
	struct ecnt_ghs_frame cl = { .msg_type = GHS_MSG_CL,
				     .revision = GHS_STD_ID_REVISION,
				     .caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS };
	struct ecnt_ghs_frame ms = { .msg_type = GHS_MSG_MS,
				     .revision = GHS_STD_ID_REVISION,
				     .caps = GHS_CAP_VDSL2 };
	struct ecnt_ghs_frame dec;
	u8 wire[32];
	size_t wlen = 0;
	bool ok = true;

	ok &= (ecnt_ghs_encode_frame(&cl, wire, sizeof(wire), &wlen) == 0);
	ok &= (ecnt_ghs_decode_frame(wire, wlen, &dec) == 0);
	wire[1] ^= 0x80;
	ok &= (ecnt_ghs_decode_frame(wire, wlen, &dec) == -EBADMSG);

	ecnt_ghs_init(&ctx, GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS | GHS_CAP_GINP, 3);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_START, NULL) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_C_TONES_DETECTED, NULL) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &cl) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &ms) == 0);
	ok &= (ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	ok &= (ctx.state == GHS_STATE_HANDOFF_VDSL2);

	seq_printf(m, "ghs_selftest: %s (final_state=%s, fcs_wire_len=%zu)\n",
		   ok ? "PASS" : "FAIL", ecnt_ghs_state_name(ctx.state), wlen);
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_ghs_selftest);

static int ecnt_dmt_open_vdsl2_selftest_show(struct seq_file *m, void *v)
{
	struct ecnt_vdsl2_ctx ctx;
	bool ok = true;

	ok &= (ecnt_vdsl2_17a_tone_dir(100) == VDSL2_DIR_DS);
	ok &= (ecnt_vdsl2_17a_tone_dir(1000) == VDSL2_DIR_US);
	ok &= (ecnt_vdsl2_snr_to_bits(150, 98, 60) == 0);
	ok &= (ecnt_vdsl2_snr_to_bits(400, 98, 60) == 8);
	ok &= (ecnt_vdsl2_snr_to_bits(700, 98, 60) == 15);

	ecnt_vdsl2_init(&ctx, 60);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_START);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SYNC_OK);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_TEQ_READY);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_FEQ_READY);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_MEDLEY_DONE);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SYNC_OK);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SOC_EXCHANGE_OK);
	ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SOC_EXCHANGE_OK);
	ok &= (ctx.state == VDSL2_ST_SHOWTIME && ctx.ptm_link_ready);

	seq_printf(m, "vdsl2_selftest: %s (profile=17a, state=%s, transitions=%u, ptm_ready=%d)\n",
		   ok ? "PASS" : "FAIL", ecnt_vdsl2_state_name(ctx.state),
		   ctx.transitions, ctx.ptm_link_ready);
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_vdsl2_selftest);

static void m21_ghs_clean_setup(struct ecnt_dmt_hw *hw)
{
	u16 f = 15024U; /* HwFFTSetBitSteal(0x3ab0) */
	u16 t = 10922U; /* HwIfftBitStealing(0x2aaa) */

	/* GhsHwDmtSysReset (s1[929]==1, VDSL2/GHS): tutarli dal */
	iowrite32(0x00000000U, hw->dmt_base + 0x0028);
	iowrite32(0x00000000U, hw->dmt_base + 0x002c);
	iowrite8(7U, hw->dmt_base + 0x0015); /* TxIdft = 7 */
	iowrite8(0U, hw->dmt_base + 0x001b); /* TxIfft = 0 */
	iowrite8(4U, hw->dmt_base + 0x001a); /* RxIdft = 4 */
	iowrite8(2U, hw->dmt_base + 0x0019); /* RxFft  = 2 */
	iowrite8(0U, hw->dmt_base + 0x0017); /* xDSLMode = 0 (onceki 3 yanlis dal karisimiydi) */
	iowrite32(48U, hw->dmt_base + 0x051c); /* HwSymGenGenericPrbs(48, 6) */
	iowrite32(6U, hw->dmt_base + 0x0520);
	/* GhsHwFFTIFFTReset */
	iowrite8(f & 3U, hw->dmt_base + 0x0583);
	iowrite8((f >> 2) & 3U, hw->dmt_base + 0x0582);
	iowrite8((f >> 4) & 3U, hw->dmt_base + 0x0581);
	iowrite8((f >> 6) & 3U, hw->dmt_base + 0x0580);
	iowrite8((f >> 8) & 3U, hw->dmt_base + 0x0587);
	iowrite8((f >> 10) & 3U, hw->dmt_base + 0x0586);
	iowrite8((f >> 12) & 3U, hw->dmt_base + 0x0585);
	iowrite8(t & 3U, hw->dmt_base + 0x05c3);
	iowrite8((t >> 2) & 3U, hw->dmt_base + 0x05c2);
	iowrite8((t >> 4) & 3U, hw->dmt_base + 0x05c1);
	iowrite8((t >> 6) & 3U, hw->dmt_base + 0x05c0);
	iowrite8((t >> 8) & 3U, hw->dmt_base + 0x05c7);
	iowrite8((t >> 10) & 3U, hw->dmt_base + 0x05c6);
	iowrite8((t >> 12) & 3U, hw->dmt_base + 0x05c5);
	/* GhsHwTeqReset + Window off */
	iowrite8(0U, hw->dmt_base + 0x0901);
	iowrite8(0U, hw->dmt_base + 0x0902);
	iowrite8(0U, hw->dmt_base + 0x0903);
	iowrite16(0U, hw->dmt_base + 0x094c);
	iowrite16(0U, hw->dmt_base + 0x094e);
	iowrite16(0U, hw->dmt_base + 0x0952);
	iowrite32(0x00000000U, hw->dmt_base + 0x0780);
	iowrite32(0x00000000U, hw->dmt_base + 0x0794);
	iowrite32(0x00000000U, hw->dmt_base + 0x07a0);
	iowrite32(0x00000000U, hw->dmt_base + 0x07a4);
	/* Showtime QAM/TEQ/DIAG kalintilarini temizle (GhsDmtReset oncesi) */
	ecnt_vdsl_hw_write_qam_cfg(hw, 0x0000U, 0x0000U);
	ecnt_vdsl_hw_write_qam_tcm(hw, 0U, 0x0000U);
	iowrite8(0U, hw->dmt_base + 0x0908);
	iowrite8(0U, hw->dmt_base + 0x08c1);
	iowrite8(0U, hw->dmt_base + 0x0c38);
	/* GhsRxTabSetInit: HwFeqRxTblWrite (0x8000, 2912 girdi!) */
	ecnt_ghs_hw_init_rx_feq_tbl(hw);
}

static u8 m21_load_tones_and_swap(struct ecnt_dmt_hw *hw, const u16 *tones,
				  size_t n_tones, u16 pwr)
{
	u16 i;
	size_t ti;
	u8 cur_pg, nxt_pg;

	ecnt_ghs_hw_tx_quiet(hw, 40U);
	msleep(20);
	iowrite16(0U, hw->dmt_base + 0x0e02);
	iowrite16(1023U, hw->dmt_base + 0x0e00);
	iowrite16(1024U, hw->dmt_base + 0x0e46);
	iowrite16(1024U, hw->dmt_base + 0x001e);
	iowrite16(0U, hw->dmt_base + 0x0e82);
	iowrite16(511U, hw->dmt_base + 0x0e80);
	iowrite16(512U, hw->dmt_base + 0x0ec6);
	iowrite16(512U, hw->dmt_base + 0x001c);
	iowrite8(1U, hw->dmt_base + 0x0023);

	for (i = 0; i < 2520U; i++) {
		u32 g = 0U;

		for (ti = 0; ti < n_tones; ti++) {
			if (i == tones[ti]) {
				g = ((u32)(pwr & 0x0fffU) << 16);
				break;
			}
		}
		iowrite32(g | (i & 0x0fffU), hw->dmt_base + 0xc000U + ((u32)i * 4U));
	}
	cur_pg = ioread8(hw->dmt_base + 0x0407) & 1U;
	nxt_pg = cur_pg ? 0U : 1U;
	iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), hw->dmt_base + 0x0500);
	msleep(20);
	return nxt_pg;
}

/*
 * M24: Stok GhsTxTabSetInit (s4[923]==1: A43 + B43 + V43 birlikte) TX_QAM tablosu
 *   A43 US:  9, 17, 25    (pwr=0x0fff)
 *   B43 US: 37, 45, 53    (pwr=0x0fff)
 *   V43 US: 944, 972, 999 (pwr=0x03ff)
 */
static u32 m23_qam_read_table(struct ecnt_dmt_hw *hw, u16 idx)
{
	u32 qrb = 0U;
	int k;

	iowrite16(idx & 0x0fffU, hw->dmt_base + 0x0426);
	iowrite8(1U, hw->dmt_base + 0x0425);
	for (k = 0; k < 100; k++) {
		qrb = ioread32(hw->dmt_base + 0x0428);
		if (qrb & 0x80000000U)
			break;
		udelay(2);
	}
	return qrb;
}

static void m23_write_tx_qam_table(struct ecnt_dmt_hw *hw)
{
	u16 i;

	for (i = 0; i < 2520U; i++) {
		u32 g = 0U;

		if (i == 9U || i == 17U || i == 25U ||
		    i == 37U || i == 45U || i == 53U)
			g = (0x0fffU << 16);
		else if (i == 944U || i == 972U || i == 999U)
			g = (0x03ffU << 16);
		iowrite32(g | (i & 0x0fffU), hw->dmt_base + 0xc000U + ((u32)i * 4U));
	}
}

static u8 m23_load_multi_tones_and_swap(struct ecnt_dmt_hw *hw)
{
	u8 cur_pg, nxt_pg, pg_after;
	u32 qrb_pre, qrb_post;

	ecnt_ghs_hw_tx_quiet(hw, 40U);
	msleep(20);
	iowrite16(0U, hw->dmt_base + 0x0e02);
	iowrite16(1023U, hw->dmt_base + 0x0e00);
	iowrite16(1024U, hw->dmt_base + 0x0e46);
	iowrite16(1024U, hw->dmt_base + 0x001e);
	iowrite16(0U, hw->dmt_base + 0x0e82);
	iowrite16(511U, hw->dmt_base + 0x0e80);
	iowrite16(512U, hw->dmt_base + 0x0ec6);
	iowrite16(512U, hw->dmt_base + 0x001c);
	iowrite8(1U, hw->dmt_base + 0x0023);

	/* Inactive (golge) sayfaya yaz, aktif sayfaya gecir ve HwQamReadTable(37) ile dogrula */
	m23_write_tx_qam_table(hw);
	cur_pg = ioread8(hw->dmt_base + 0x0407) & 1U;
	qrb_pre = m23_qam_read_table(hw, 37U);
	nxt_pg = cur_pg ? 0U : 1U;
	iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), hw->dmt_base + 0x0500);
	msleep(20);
	pg_after = ioread8(hw->dmt_base + 0x0407) & 1U;
	qrb_post = m23_qam_read_table(hw, 37U);

	/* Guvenlik agi: aktif sayfada gain=0x0fff gorunmuyorsa diger sayfayi da doldurup dene */
	if (((qrb_post >> 16) & 0x0fffU) != 0x0fffU) {
		m23_write_tx_qam_table(hw);
		nxt_pg = pg_after ? 0U : 1U;
		iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), hw->dmt_base + 0x0500);
		msleep(20);
		pg_after = ioread8(hw->dmt_base + 0x0407) & 1U;
		qrb_post = m23_qam_read_table(hw, 37U);
	}

	/* TX IFFT-in watch tone: 37 (B43 US) ve 100 (bos referans) */
	iowrite16(37U, hw->dmt_base + 0x042e);
	iowrite16(100U, hw->dmt_base + 0x042c);

	pr_info("econet_dmt_open: M23_TXQAM pg=%u->%u(nxt=%u) qrb37=%08x->%08x q0410=%08x\n",
		cur_pg, pg_after, nxt_pg, qrb_pre, qrb_post,
		ioread32(hw->dmt_base + 0x0410));
	return pg_after;
}

static void m23_run_stock_ghs(bool cold_bank, bool fast_handoff);

/* M34c: 4-QAM tek ton (2-bit) 0/90/180/270 derece ceyrek rotasyonu */
static __maybe_unused inline u8 m34c_rot_q4(u8 q, u8 rot)
{
	u8 b0 = q & 1U;
	u8 b1 = (q >> 1) & 1U;

	switch (rot & 3U) {
	case 1U: return (u8)((b0 << 1) | (b1 ^ 1U));
	case 2U: return (u8)(((b1 ^ 1U) << 1) | (b0 ^ 1U));
	case 3U: return (u8)(((b0 ^ 1U) << 1) | b1);
	default: return q & 3U;
	}
}

static __maybe_unused u8 m34c_rot_byte4(u8 raw, u8 rmask)
{
	return (u8)(m34c_rot_q4(raw & 3U, rmask & 3U) |
		    (m34c_rot_q4((raw >> 2) & 3U, (rmask >> 2) & 3U) << 2) |
		    (m34c_rot_q4((raw >> 4) & 3U, (rmask >> 4) & 3U) << 4) |
		    (m34c_rot_q4((raw >> 6) & 3U, (rmask >> 6) & 3U) << 6));
}

static __maybe_unused void m34c_dump_soc_frames(const char *tag, const struct ecnt_vdsl2_soc_rx *rx)
{
	u8 fi;
	size_t k;

	if (!rx)
		return;
	for (fi = 0; fi < rx->ok_count; fi++) {
		size_t flen = rx->ok_lens[fi];
		char hbuf[192];
		int pos = 0;
		size_t lim = flen > 48U ? 48U : flen;

		for (k = 0; k < lim && pos < (int)sizeof(hbuf) - 4; k++)
			pos += scnprintf(hbuf + pos, sizeof(hbuf) - pos, "%02x ",
					 rx->ok_frames[fi][k]);
		pr_info("econet_dmt_open: %s_OK[%u] len=%zu msg=0x%02x(%s) hex=%s\n",
			tag, fi, flen, rx->ok_frames[fi][0],
			ecnt_vdsl2_soc_msg_name(rx->ok_frames[fi][0]), hbuf);
	}
}

/* M34e: Belirli bir FEQ/SOC modunda 64 benzersiz sembol topla ve byte-tekrar / 0x7e / 0x81 istatistigi bas */
static __maybe_unused void m34e_probe_soc_mode(const char *tag, u8 trn_pat, u8 op_d, u8 op_p,
				u8 a01, u8 a09, u8 a0a, bool retrain,
				u32 rvb_poly, u8 rvb_len, u32 med_poly, u8 med_len)
{
	u32 last_s, cur_s, prev_w = 0;
	int n = 0, spin = 0, uq = 0, eq4 = 0, eq2 = 0, h7e = 0, h81 = 0, he7 = 0, h18 = 0, pop_b = 0;
	u32 samples[64];
	u32 first4[4] = { 0, 0, 0, 0 };
	u32 seen_w[16];
	int seen_n = 0, k;

	if (rvb_len) {
		iowrite32(rvb_poly, g_hw.dmt_base + 0x0a5cU);
		iowrite8(rvb_len, g_hw.dmt_base + 0x0a63U);
	}
	if (med_len) {
		iowrite32(med_poly, g_hw.dmt_base + 0x0a64U);
		iowrite8(med_len, g_hw.dmt_base + 0x0a6bU);
	}
	iowrite8(a01, g_hw.dmt_base + 0x0a01U);
	iowrite8(a09, g_hw.dmt_base + 0x0a09U);
	iowrite8(a0a, g_hw.dmt_base + 0x0a0aU);
	iowrite8(trn_pat, g_hw.dmt_base + 0x0a0bU);
	if (retrain) {
		iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
		iowrite8(1U, g_hw.dmt_base + 0x0a05U);
		iowrite8(1U, g_hw.dmt_base + 0x0a06U);
		iowrite8(1U, g_hw.dmt_base + 0x0a07U);
		msleep(15);
		iowrite8(0U, g_hw.dmt_base + 0x0a05U);
		iowrite8(0U, g_hw.dmt_base + 0x0a06U);
		iowrite8(0U, g_hw.dmt_base + 0x0a07U);
		msleep(10);
	}
	iowrite8(op_p, g_hw.dmt_base + 0x0a0fU);
	iowrite8(op_d, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	msleep(4);

	last_s = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK;
	while (n < 64 && spin < 8000) {
		cur_s = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK;
		if (cur_s != last_s) {
			u32 w = ioread32(g_hw.dmt_base + 0x0c20U);
			u8 b0 = (u8)(w & 0xffU);
			u8 b1 = (u8)((w >> 8) & 0xffU);
			u8 b2 = (u8)((w >> 16) & 0xffU);
			u8 b3 = (u8)((w >> 24) & 0xffU);
			bool dup = false;

			samples[n] = w;
			if (n < 4) first4[n] = w;
			for (k = 0; k < seen_n; k++) {
				if (seen_w[k] == w) { dup = true; break; }
			}
			if (!dup && seen_n < 16)
				seen_w[seen_n++] = w;
			if (n == 0 || w != prev_w) { uq++; prev_w = w; }
			if (b0 == b1 && b1 == b2 && b2 == b3) eq4++;
			if (b0 == b1) eq2++;
			if (b0 == 0x7eU) h7e++;
			else if (b0 == 0x81U) h81++;
			else if (b0 == 0xe7U) he7++;
			else if (b0 == 0x18U) h18++;
			if (b0 == 0x00U || b0 == 0xffU) pop_b++;
			last_s = cur_s;
			n++;
		} else {
			udelay(20);
		}
		spin++;
	}
	(void)samples;
	pr_info("econet_dmt_open: M34E[%s] p=%u op=%u/%u a=(%u,%u,%u) rt=%d n=%d chg=%d uniq=%d eq4=%d eq2=%d h=(7e:%d 81:%d e7:%d 18:%d ff00:%d) w=%08x/%08x/%08x/%08x\n",
		tag, trn_pat, op_d, op_p, a01, a09, a0a, retrain ? 1 : 0,
		n, uq, seen_n, eq4, eq2, h7e, h81, he7, h18, pop_b,
		first4[0], first4[1], first4[2], first4[3]);
}

static __maybe_unused void m34f_analyze_soc(const char *tag, int cap_n, struct ecnt_vdsl2_soc_rx *rx, bool invert)
{
	int s, non_flag = 0;
	u32 eq4 = 0, ok_v = 0, h7e = 0, h81 = 0, h00 = 0, hff = 0;
	u8 prev_b = 0xffU;
	char sbuf[220];
	int spos = 0, slog = 0;

	if (!rx)
		return;
	ecnt_vdsl2_soc_rx_init(rx);
	for (s = 0; s < cap_n; s++) {
		u32 cw = g_irq_vdsl_soc_c20[s];
		u8 sb[4] = {
			(u8)(cw & 0xffU),
			(u8)((cw >> 8) & 0xffU),
			(u8)((cw >> 16) & 0xffU),
			(u8)((cw >> 24) & 0xffU),
		};
		bool ok = false;
		u8 vb;

		if (sb[0] == sb[1] && sb[1] == sb[2] && sb[2] == sb[3])
			eq4++;
		vb = ecnt_vdsl2_soc_vote4(sb, &ok);
		if (ok) {
			if (invert)
				vb = (u8)(~vb);
			ok_v++;
			if (vb == 0x7eU) h7e++;
			else if (vb == 0x81U) h81++;
			else if (vb == 0x00U) h00++;
			else if (vb == 0xffU) hff++;
			if (vb != 0x7eU && vb != 0x81U)
				non_flag++;
			if ((s < 16 || vb != prev_b) && slog < 48 && spos < (int)sizeof(sbuf) - 4) {
				spos += scnprintf(sbuf + spos, sizeof(sbuf) - spos, "%02x ", vb);
				slog++;
			}
			prev_b = vb;
			ecnt_vdsl2_soc_rx_push(rx, vb);
		}
	}
	pr_info("econet_dmt_open: M34F[%s] cap=%d eq4=%u ok=%u h=(7e:%u 81:%u 00:%u ff:%u oth:%d) flg=%u idl=%u fcs=%u/%u\n",
		tag, cap_n, eq4, ok_v, h7e, h81, h00, hff, non_flag,
		rx->flags_seen, rx->idle_seen, rx->fcs_ok_count, rx->bad_fcs_count);
	if (!invert)
		pr_info("econet_dmt_open: M34F_STREAM[%s] %s\n", tag, spos ? sbuf : "(empty)");
	if (rx->ok_count > 0U)
		m34c_dump_soc_frames(tag, rx);
}

static __maybe_unused int m34j_probe(const char *tag, u8 pat, u8 op07, u8 op30)
{
	u32 last_s, cur_s, w0 = 0, w1 = 0, w2 = 0, w3 = 0, c24 = 0;
	u32 seen[16] = { 0 };
	int n = 0, spin = 0, eq4 = 0, h7e = 0, h81 = 0, chg = 0, uniq = 0, k;
	u32 prev = 0;

	iowrite8(pat, g_hw.dmt_base + 0x0a0bU);
	iowrite8(op07, g_hw.dmt_base + 0x0a0fU);
	iowrite8(op30, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	msleep(5);
	last_s = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK;
	while (n < 64 && spin < 10000) {
		cur_s = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK;
		if (cur_s != last_s) {
			u32 w = ioread32(g_hw.dmt_base + 0x0c20U);
			u8 b0 = (u8)w, b1 = (u8)(w >> 8), b2 = (u8)(w >> 16), b3 = (u8)(w >> 24);
			bool found = false;

			if (n == 0) { w0 = w; c24 = ioread32(g_hw.dmt_base + 0x0c24U); }
			else if (n == 1) w1 = w;
			else if (n == 2) w2 = w;
			else if (n == 3) w3 = w;
			if (n == 0 || w != prev) { chg++; prev = w; }
			for (k = 0; k < uniq; k++) {
				if (seen[k] == w) { found = true; break; }
			}
			if (!found && uniq < 16) seen[uniq++] = w;
			if (b0 == b1 && b1 == b2 && b2 == b3) eq4++;
			if (b0 == 0x7eU) h7e++;
			else if (b0 == 0x81U) h81++;
			last_s = cur_s;
			n++;
		} else {
			udelay(20);
		}
		spin++;
	}
	pr_info("econet_dmt_open: M34J[%s] p=%u op=%u/%u n=%d chg=%d uniq=%d eq4=%d h=(7e:%d 81:%d) c24=%08x w=%08x/%08x/%08x/%08x c30=%08x\n",
		tag, pat, op07, op30, n, chg, uniq, eq4, h7e, h81, c24, w0, w1, w2, w3,
		ioread32(g_hw.dmt_base + 0x0c30U));
	return eq4;
}

static __maybe_unused void m34j_ldm5_scan(int cap_n, struct ecnt_vdsl2_soc_rx *rx, u32 mask, const char *tag)
{
	int k, ph, pol, s;
	u32 best_ok = 0, best_bad = 0, best_flg = 0;
	int best_k = 0, best_ph = 0, best_pol = 0;

	if (!rx || cap_n < 160)
		return;
	for (k = 0; k < 4; k++) {
		for (pol = 0; pol < 2; pol++) {
			for (ph = 0; ph < 5; ph++) {
				u8 cur = 0;
				int bpos = 0;

				ecnt_vdsl2_soc_rx_init(rx);
				for (s = ph; s + 5 <= cap_n; s += 5) {
					int j, ones = 0;

					for (j = 0; j < 5; j++) {
						u8 b = (u8)(((g_irq_vdsl_soc_c20[s + j] ^ mask) >> (k * 8)) & 0xffU);
						/* 0x7e->pop=6 (1), 0x81->pop=2 (0)! */
						if (hweight8(b) >= 4) ones++;
					}
					if ((ones >= 3) ^ (pol != 0))
						cur |= (u8)(1U << bpos);
					bpos++;
					if (bpos == 8) {
						ecnt_vdsl2_soc_rx_push(rx, cur);
						cur = 0;
						bpos = 0;
					}
				}
				if (rx->fcs_ok_count > best_ok ||
				    (rx->fcs_ok_count == best_ok && rx->flags_seen > best_flg)) {
					best_ok = rx->fcs_ok_count;
					best_bad = rx->bad_fcs_count;
					best_flg = rx->flags_seen;
					best_k = k; best_ph = ph; best_pol = pol;
				}
				if (rx->ok_count > 0U) {
					char t2[48];

					snprintf(t2, sizeof(t2), "LDM_%s_b%d_p%d_i%d", tag, k, ph, pol);
					m34c_dump_soc_frames(t2, rx);
				}
			}
		}
	}
	pr_info("econet_dmt_open: M34J_LDM5[%s] best=b%d/ph=%d/pol=%d flg=%u fcs=%u/%u\n",
		tag, best_k, best_ph, best_pol, best_flg, best_ok, best_bad);
}

static void m34h_decode_masked(int cap_n, struct ecnt_vdsl2_soc_rx *rx, u32 mask, const char *tag)
{
	static const char *const knames[4] = { "b0", "b1", "b2", "b3" };
	int k, s, rev, inv;
	u32 best_ok = 0, best_flg = 0, best_bad = 0;
	u8 best_k = 0, best_rev = 0, best_inv = 0;

	if (!rx || cap_n < 16)
		return;
	for (k = 0; k < 4; k++) {
		for (inv = 0; inv < 2; inv++) {
			for (rev = 0; rev < 2; rev++) {
				ecnt_vdsl2_soc_rx_init(rx);
				for (s = 0; s < cap_n; s++) {
					u32 u = g_irq_vdsl_soc_c20[s] ^ mask;
					u8 b = (u8)((u >> (k * 8)) & 0xffU);

					if (inv) b = (u8)(~b);
					if (rev) {
						b = (u8)(((b & 0xf0U) >> 4) | ((b & 0x0fU) << 4));
						b = (u8)(((b & 0xccU) >> 2) | ((b & 0x33U) << 2));
						b = (u8)(((b & 0xaaU) >> 1) | ((b & 0x55U) << 1));
					}
					ecnt_vdsl2_soc_rx_push(rx, b);
				}
				if (rx->fcs_ok_count > best_ok ||
				    (rx->fcs_ok_count == best_ok && rx->flags_seen > best_flg)) {
					best_ok = rx->fcs_ok_count;
					best_bad = rx->bad_fcs_count;
					best_flg = rx->flags_seen;
					best_k = (u8)k;
					best_inv = (u8)inv;
					best_rev = (u8)rev;
				}
				if (rx->ok_count > 0U) {
					char t2[48];

					snprintf(t2, sizeof(t2), "%s_%s_i%d_r%d", tag, knames[k], inv, rev);
					m34c_dump_soc_frames(t2, rx);
				}
			}
		}
	}
	pr_info("econet_dmt_open: M34H_DEC[%s] mask=%08x best=%s/inv=%u/rev=%u flg=%u fcs=%u/%u\n",
		tag, mask, knames[best_k], best_inv, best_rev, best_flg, best_ok, best_bad);
}

static void m35b_log_band_fft(const char *tag, u16 s0, u16 s1);

static void m35i_reset_hist(void)
{
	memset(g_irq_vdsl_bhist, 0, sizeof(g_irq_vdsl_bhist));
	g_irq_vdsl_rvb_or = 0U;
	g_irq_vdsl_rvb_low1_cnt = 0U;
	g_irq_vdsl_c20_b0_uniq = 0U;
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;
}

static void m35i_dump_phase(const char *tag, int syms_start)
{
	u32 top_c[8] = { 0 };
	u8 top_b[8] = { 0 };
	int i, k, syms = atomic_read(&g_irq_vdsl_soc_count) - syms_start;
	u32 oth_seen = 0U;

	for (i = 0; i < 256; i++) {
		u32 c = g_irq_vdsl_bhist[i];

		if (c == 0U)
			continue;
		if (i != 0x7e && i != 0x81 && i != 0x17 && i != 0xe8)
			oth_seen += c;
		for (k = 0; k < 8; k++) {
			if (c > top_c[k]) {
				int m;

				for (m = 7; m > k; m--) {
					top_c[m] = top_c[m - 1];
					top_b[m] = top_b[m - 1];
				}
				top_c[k] = c;
				top_b[k] = (u8)i;
				break;
			}
		}
	}
	pr_info("econet_dmt_open: M35I[%s] syms=%d uniq_b0=%u rvb_or=%x rvb_b0=%u afe=%08x ac4=%08x c30=%08x h=(%u,%u,%u,%u,%u,%u) b01=%u bfe=%u oth=%u\n",
		tag, syms, g_irq_vdsl_c20_b0_uniq, g_irq_vdsl_rvb_or, g_irq_vdsl_rvb_low1_cnt,
		ioread32(g_hw.dmt_base + 0x0808U), ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0c30U),
		g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
		g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
		g_irq_vdsl_bhist[0x01], g_irq_vdsl_bhist[0xfe], oth_seen);
	pr_info("econet_dmt_open: M35I_TOP[%s] %02x:%u %02x:%u %02x:%u %02x:%u %02x:%u %02x:%u %02x:%u %02x:%u\n",
		tag,
		top_b[0], top_c[0], top_b[1], top_c[1], top_b[2], top_c[2], top_b[3], top_c[3],
		top_b[4], top_c[4], top_b[5], top_c[5], top_b[6], top_c[6], top_b[7], top_c[7]);
	/* b0 != 7e/81/17/e8 ve ev tamponundaki ilk 8 benzersiz deger */
	{
		int ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
		int u = 0;
		u32 seen[8] = { 0 };

		if (ev_n > (int)ECNT_VDSL_EV_CAP)
			ev_n = (int)ECNT_VDSL_EV_CAP;
		for (i = 0; i < ev_n && u < 8; i++) {
			u32 v = g_irq_vdsl_ev_c20[i];
			int dup = 0;

			for (k = 0; k < u; k++) {
				if (seen[k] == v) {
					dup = 1;
					break;
				}
			}
			if (!dup) {
				seen[u++] = v;
				pr_info("econet_dmt_open: M35I_EV[%s:%d] s=%u c20=%08x c24=%08x\n",
					tag, u - 1, g_irq_vdsl_ev_idx[i], v, g_irq_vdsl_ev_c24[i]);
			}
		}
	}
}

static void m35f_write_tx_tbl(u16 lin_gain, u8 bits);

static void m35i_run_vdsl2_long(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int rc, it, tr, s0, p;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35I_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35I_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}
	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35ILK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35I_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* TX kapali */

	/* IRQ-19 kesintisiz watch_mode=true silahla */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz 1: 8.0s kesintisiz TXOFF (P4_11) */
	s0 = atomic_read(&g_irq_vdsl_soc_count);
	msleep(8000);
	m35i_dump_phase("TXOFF_P4_8S", s0);

	/* Faz 2: 2.0s TXOFF (P8_01 - stok Vdsl2RQuiet1 L412976!) */
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	msleep(20);
	m35i_reset_hist();
	s0 = atomic_read(&g_irq_vdsl_soc_count);
	msleep(2000);
	m35i_dump_phase("TXOFF_P8_2S", s0);

	/* Faz 3: 2.0s TXOFF (P0_01) */
	iowrite8(0U, g_hw.dmt_base + 0x0a0bU);
	msleep(20);
	m35i_reset_hist();
	s0 = atomic_read(&g_irq_vdsl_soc_count);
	msleep(2000);
	m35i_dump_phase("TXOFF_P0_2S", s0);

	/* Faz 4: 6.0s TXON (P4_11 + Showtime 0x0400=0x00f300e2 + up=2 + G8K + bits=0) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;
	(void)ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	iowrite32(0x00f300e2U, g_hw.dmt_base + 0x0400U); /* ro_snap v3 Showtime QAM! */
	iowrite8(2U, g_hw.dmt_base + 0x0800U);
	iowrite32(0x000e39f5U, g_hw.dmt_base + 0x0888U);
	iowrite8(0U, g_hw.dmt_base + 0x0411U);
	m35f_write_tx_tbl(8192U, 0U);
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	iowrite8(0U, g_hw.dmt_base + 0x0873U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	m35i_reset_hist();
	s0 = atomic_read(&g_irq_vdsl_soc_count);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
					       true, true, 0U, true);
	for (p = 0; p < 12; p++) {
		u8 stf = ioread8(g_hw.dmt_base + 0x0507U);
		u16 dtf = ioread16(g_hw.dmt_base + 0x051aU);

		if (stf >= 5U && dtf >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf,
							(u16)hdlc_len, 1023U, 512U);
		}
		msleep(500);
	}
	m35i_dump_phase("TXON_Q0400_6S", s0);
	pr_info("econet_dmt_open: M35I_TXREGS 0400=%08x 0410=%08x 0500=%08x 0510=%08x 051c=%08x 0520=%08x 0024=%08x 0028=%08x 002c=%08x\n",
		ioread32(g_hw.dmt_base + 0x0400U), ioread32(g_hw.dmt_base + 0x0410U),
		ioread32(g_hw.dmt_base + 0x0500U), ioread32(g_hw.dmt_base + 0x0510U),
		ioread32(g_hw.dmt_base + 0x051cU), ioread32(g_hw.dmt_base + 0x0520U),
		ioread32(g_hw.dmt_base + 0x0024U), ioread32(g_hw.dmt_base + 0x0028U),
		ioread32(g_hw.dmt_base + 0x002cU));

	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35I_DONE total_syms=%d irq=%d\n",
		atomic_read(&g_irq_vdsl_soc_count), atomic_read(&g_irq_count));
}

static void m35j_dump_seq(const char *tag, int n_syms)
{
	int i, j;

	for (i = 0; i < n_syms; i += 16) {
		char line[160];
		int pos = 0, lim = (i + 16 < n_syms) ? (i + 16) : n_syms;

		for (j = i; j < lim && pos < (int)sizeof(line) - 4; j++)
			pos += scnprintf(line + pos, sizeof(line) - pos, "%02x ",
					 (u8)(g_irq_vdsl_soc_c20[j] & 0xffU));
		pr_info("econet_dmt_open: M35J[%s:%03d] %s\n", tag, i, line);
	}
}


static void m35k_scan_soc_buf(const char *tag, int n_syms)
{
	static struct ecnt_vdsl2_soc_rx rx_n, rx_i;
	int i, lim = n_syms;

	if (lim > (int)ECNT_VDSL_SOC_CAP)
		lim = (int)ECNT_VDSL_SOC_CAP;
	ecnt_vdsl2_soc_rx_init(&rx_n);
	ecnt_vdsl2_soc_rx_init(&rx_i);
	for (i = 0; i < lim; i++) {
		u32 w = g_irq_vdsl_soc_c20[i];
		u8 b[4] = {
			(u8)(w & 0xffU),
			(u8)((w >> 8) & 0xffU),
			(u8)((w >> 16) & 0xffU),
			(u8)((w >> 24) & 0xffU),
		};
		bool ok = false;
		u8 v = ecnt_vdsl2_soc_vote4(b, &ok);

		if (ok) {
			ecnt_vdsl2_soc_rx_push(&rx_n, v);
			ecnt_vdsl2_soc_rx_push(&rx_i, (u8)(v ^ 0xffU));
		}
	}
	pr_info("econet_dmt_open: M35K_SOC[%s] n=%d norm(fl=%u id=%u ok=%u bad=%u) inv(fl=%u id=%u ok=%u bad=%u)\n",
		tag, lim,
		rx_n.flags_seen, rx_n.idle_seen, rx_n.fcs_ok_count, rx_n.bad_fcs_count,
		rx_i.flags_seen, rx_i.idle_seen, rx_i.fcs_ok_count, rx_i.bad_fcs_count);
	if (rx_n.ok_count > 0U)
		m34c_dump_soc_frames(tag, &rx_n);
	if (rx_i.ok_count > 0U)
		m34c_dump_soc_frames(tag, &rx_i);
}


static void m35l_feq_train_and_watch(const char *tag, u8 train_pat, u8 watch_pat, u8 diag_mode, int watch_ms, int dump_n)
{
	u8 chdly_fsm = 0xffU;
	u32 chdly_idx = 0U;
	int tr, s0, n;

	/* 1) PLL VCXO init (-226) + HoldOver=1 + TEQ ChDly */
	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);
	msleep(1);
	iowrite16(0xff1eU, g_hw.dmt_base + 0x0ac6U);
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U);
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);

	for (tr = 0; tr < 4; tr++) {
		iowrite8(train_pat, g_hw.dmt_base + 0x0a0bU);
		msleep(4);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		if (chdly_idx == 0x01000003U || (chdly_idx & 0x00ffff00U) == 0U)
			break;
	}

	/* 2) Stok Vdsl2RQuiet1 FEQ egitimi (0x0a2b=1!) */
	iowrite32(0x00000500U, g_hw.dmt_base + 0x0a64U);
	iowrite8(11U, g_hw.dmt_base + 0x0a6bU);
	iowrite32(0U, g_hw.dmt_base + 0x0a00U);
	iowrite32(0U, g_hw.dmt_base + 0x0a04U);
	iowrite32(0U, g_hw.dmt_base + 0x0a08U);
	iowrite32(0U, g_hw.dmt_base + 0x0a0cU);
	iowrite32(0U, g_hw.dmt_base + 0x0a10U);
	iowrite8(1U, g_hw.dmt_base + 0x0a01U);      /* AutoTrnPatGen(1) */
	iowrite8(1U, g_hw.dmt_base + 0x0a2bU);      /* HwFeqPllActFeqFilt(1) */
	iowrite8(4U, g_hw.dmt_base + 0x0a37U);      /* UThreshold(4) */
	iowrite8(0U, g_hw.dmt_base + 0x0a35U);
	iowrite8(0U, g_hw.dmt_base + 0x0a36U);
	iowrite8(0U, g_hw.dmt_base + 0x0a29U);      /* PilotNum=0 (1 pilot) */
	iowrite16(128U, g_hw.dmt_base + 0x0a2eU);   /* Pilot1=128 */
	iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
	iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
	iowrite8(train_pat, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a05U);
	iowrite8(1U, g_hw.dmt_base + 0x0a06U);
	iowrite8(1U, g_hw.dmt_base + 0x0a07U);
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0a05U);
	iowrite8(0U, g_hw.dmt_base + 0x0a06U);
	iowrite8(0U, g_hw.dmt_base + 0x0a07U);
	iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
	msleep(70);                                 /* ~280 sembol */
	iowrite8(0U, g_hw.dmt_base + 0x0ac2U);      /* HwPllHoldOver(0) */
	msleep(25);                                 /* +100 sembol (toplam ~382) */

	/* 3) SOC dinleme modu */
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(watch_pat, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(diag_mode, g_hw.dmt_base + 0x0c39U);
	iowrite8(1U, g_hw.dmt_base + 0x0873U);      /* TX DAC kapali */
	msleep(4);

	pr_info("econet_dmt_open: M35L_START[%s] tr=%d fsm=%u chdly=%08x ac4=%08x acc=%08x c20=%08x c24=%08x\n",
		tag, tr, chdly_fsm, chdly_idx,
		ioread32(g_hw.dmt_base + 0x0ac4U), ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0c20U), ioread32(g_hw.dmt_base + 0x0c24U));

	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	s0 = 0;
	msleep(watch_ms);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase(tag, s0);
	m35k_scan_soc_buf(tag, n);
	m35j_dump_seq(tag, n > dump_n ? dump_n : n);
}


static void m35m_dump_non7e(const char *tag, int n_syms)
{
	int i, lim = n_syms, found = 0;
	char line[96];
	int pos = 0;

	if (lim > (int)ECNT_VDSL_SOC_CAP)
		lim = (int)ECNT_VDSL_SOC_CAP;
	for (i = 0; i < lim && found < 64; i++) {
		u32 w = g_irq_vdsl_soc_c20[i];
		u8 b0 = (u8)(w & 0xffU);

		if (b0 == 0x7eU || b0 == 0x81U)
			continue;
		if (found == 0)
			pr_info("econet_dmt_open: M35M_NON7E_FIRST[%s] s=%d c20=%08x c24=%08x\n",
				tag, i, w, g_irq_vdsl_soc_c24[i]);
		pos += scnprintf(line + pos, sizeof(line) - pos, "%02x ", b0);
		found++;
		if ((found % 16) == 0) {
			pr_info("econet_dmt_open: M35M_N7E[%s:%02d] %s\n", tag, found - 16, line);
			pos = 0;
		}
	}
	if (pos > 0)
		pr_info("econet_dmt_open: M35M_N7E[%s:tail] %s\n", tag, line);
}

static void m35m_train_and_watch(const char *tag, u16 vcxo_init, bool holdover_after,
				 u8 op0f_after, u8 op0e_after, int watch_ms)
{
	u8 chdly_fsm = 0xffU;
	u32 chdly_idx = 0U;
	int tr, n;

	/* 1) PLL VCXO init + HoldOver=1 */
	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);
	msleep(1);
	iowrite16(vcxo_init, g_hw.dmt_base + 0x0ac6U);
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U);
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);

	/* 2) ChDly = 0x01000003 garantisi (M35j yontemi: 0x0a14=0x00140014 + 0x0a0b=10) */
	for (tr = 0; tr < 6; tr++) {
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		if (chdly_idx == 0x01000003U || (chdly_idx & 0x00ffff00U) == 0U)
			break;
	}

	/* 3) Stok Vdsl2RQuiet1 FEQ egitimi: P=4 + OpMode=2/2 + 0x0a2b=1 */
	iowrite32(0x00000500U, g_hw.dmt_base + 0x0a64U);
	iowrite8(11U, g_hw.dmt_base + 0x0a6bU);
	iowrite32(0U, g_hw.dmt_base + 0x0a00U);
	iowrite32(0U, g_hw.dmt_base + 0x0a04U);
	iowrite32(0U, g_hw.dmt_base + 0x0a08U);
	iowrite32(0U, g_hw.dmt_base + 0x0a0cU);
	iowrite32(0U, g_hw.dmt_base + 0x0a10U);
	iowrite8(1U, g_hw.dmt_base + 0x0a01U);      /* AutoTrnPatGen(1) */
	iowrite8(1U, g_hw.dmt_base + 0x0a2bU);      /* HwFeqPllActFeqFilt(1) */
	iowrite8(4U, g_hw.dmt_base + 0x0a37U);      /* UThreshold(4) */
	iowrite8(0U, g_hw.dmt_base + 0x0a35U);
	iowrite8(0U, g_hw.dmt_base + 0x0a36U);
	iowrite8(0U, g_hw.dmt_base + 0x0a29U);      /* PilotNum=0 (1 pilot) */
	iowrite16(128U, g_hw.dmt_base + 0x0a2eU);   /* Pilot1=128 */
	iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
	iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);      /* STOK: P=4 train */
	iowrite8(1U, g_hw.dmt_base + 0x0a05U);
	iowrite8(1U, g_hw.dmt_base + 0x0a06U);
	iowrite8(1U, g_hw.dmt_base + 0x0a07U);
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0a05U);
	iowrite8(0U, g_hw.dmt_base + 0x0a06U);
	iowrite8(0U, g_hw.dmt_base + 0x0a07U);
	iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
	msleep(70);
	iowrite8(holdover_after ? 1U : 0U, g_hw.dmt_base + 0x0ac2U);
	msleep(25);

	/* 4) STOK Vdsl2RQuiet1 SOC dinleme: P=8, DiagMode=1, TX DAC kapali */
	iowrite8(op0f_after, g_hw.dmt_base + 0x0a0fU);
	iowrite8(op0e_after, g_hw.dmt_base + 0x0a0eU);
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(1U, g_hw.dmt_base + 0x0c39U);
	iowrite8(1U, g_hw.dmt_base + 0x0873U);
	msleep(4);

	pr_info("econet_dmt_open: M35M_START[%s] tr=%d fsm=%u chdly=%08x ho=%d op=%u/%u ac4=%08x acc=%08x c20=%08x\n",
		tag, tr, chdly_fsm, chdly_idx, holdover_after ? 1 : 0, op0f_after, op0e_after,
		ioread32(g_hw.dmt_base + 0x0ac4U), ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0c20U));

	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	msleep(watch_ms);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase(tag, 0);
	m35k_scan_soc_buf(tag, n);
	m35j_dump_seq(tag, n > 128 ? 128 : n);
	m35m_dump_non7e(tag, n);
}



static void m35o_dump_rx_tbl_soc_ro(const char *tag)
{
	u32 seq;
	u16 soc_tones[48], sync_tones[32];
	u8 soc_bits[48];
	int nsoc = 0, nsync = 0, i, pos;
	char buf[256];

	for (seq = 0; seq < 2912U; seq++) {
		u32 v = ioread32(g_hw.dmt_base + 0x8000U + seq * 4U);
		u8 b = (u8)((v >> 12) & 0xfU);
		u16 t = (u16)(v & 0x0fffU);

		if (b != 0U && nsoc < 48) {
			soc_tones[nsoc] = t;
			soc_bits[nsoc] = b;
			nsoc++;
		}
		if ((v & BIT(31)) && nsync < 32) {
			sync_tones[nsync] = t;
			nsync++;
		}
	}
	pos = 0;
	for (i = 0; i < nsoc && pos < 230; i++)
		pos += scnprintf(buf + pos, sizeof(buf) - pos, "%u:%x ", soc_tones[i], soc_bits[i]);
	pr_info("econet_dmt_open: M35O_RXSOC[%s] n=%d: %s\n", tag, nsoc, buf);
	pos = 0;
	for (i = 0; i < nsync && pos < 230; i++)
		pos += scnprintf(buf + pos, sizeof(buf) - pos, "%u ", sync_tones[i]);
	pr_info("econet_dmt_open: M35O_RXSYN[%s] n=%d: %s\n", tag, nsync, buf);
}

static void m35o_run_stock_trace(void)
{
	unsigned long t0 = jiffies;
	unsigned long end = t0 + msecs_to_jiffies(16000);
	u32 p_mode = 0xffffffffU, p_a08 = 0xffffffffU, p_a0c = 0xffffffffU;
	u32 p_a28 = 0xffffffffU, p_a2c = 0xffffffffU, p_ac0 = 0xffffffffU;
	u32 p_c38 = 0xffffffffU, p_870 = 0xffffffffU, p_500 = 0xffffffffU;
	u32 p_800 = 0xffffffffU, p_410 = 0xffffffffU, p_944 = 0xffffffffU;
	u32 last_sym = 0xffffffffU;
	int reg_ev = 0, soc_ev = 0, vdsl_seen = 0, tbl_dumped = 0, dac_dumped = 0;

	pr_info("econet_dmt_open: M35O_START ro_trace 16s\n");
	while (time_before(jiffies, end)) {
		u32 mode = ioread32(g_hw.dmt_base + 0x0014U);
		u32 a08  = ioread32(g_hw.dmt_base + 0x0a08U);
		u32 a0c  = ioread32(g_hw.dmt_base + 0x0a0cU);
		u32 a28  = ioread32(g_hw.dmt_base + 0x0a28U);
		u32 a2c  = ioread32(g_hw.dmt_base + 0x0a2cU);
		u32 ac0  = ioread32(g_hw.dmt_base + 0x0ac0U);
		u32 c38  = ioread32(g_hw.dmt_base + 0x0c38U);
		u32 r870 = ioread32(g_hw.dmt_base + 0x0870U);
		u32 r500 = ioread32(g_hw.dmt_base + 0x0500U);
		u32 r800 = ioread32(g_hw.dmt_base + 0x0800U);
		u32 r410 = ioread32(g_hw.dmt_base + 0x0410U);
		u32 r944 = ioread32(g_hw.dmt_base + 0x0944U);
		u32 ms   = jiffies_to_msecs(jiffies - t0);
		bool is_vdsl = ((mode & 0xffU) == 5U);

		if (is_vdsl)
			vdsl_seen = 1;

		if (mode != p_mode || a08 != p_a08 || a0c != p_a0c ||
		    a28 != p_a28 || a2c != p_a2c || ac0 != p_ac0 ||
		    (c38 & 0xffff0000U) != (p_c38 & 0xffff0000U) ||
		    r870 != p_870 || r800 != p_800 || r410 != p_410 ||
		    (is_vdsl && (r500 != p_500 || r944 != p_944))) {
			if (reg_ev < 90) {
				pr_info("econet_dmt_open: M35O_REG[%02d] t=%ums m=%08x a08=%08x a0c=%08x a28=%08x a2c=%08x ac0=%08x ac4=%08x c38=%08x 870=%08x 800=%02x 410=%08x 500=%08x 944=%08x afe=%08x\n",
					reg_ev, ms, mode, a08, a0c, a28, a2c, ac0,
					ioread32(g_hw.dmt_base + 0x0ac4U), c38, r870,
					r800 & 0xffU, r410, r500, r944,
					ioread32(g_hw.dmt_base + 0x0808U));
			}
			reg_ev++;
			if (is_vdsl && !tbl_dumped && (a08 & 0xffU) == 8U && (a0c & 0xffffU) != 0x0202U) {
				tbl_dumped = 1;
				m35o_dump_rx_tbl_soc_ro("P8_SOC");
			}
			if (is_vdsl && !dac_dumped && (p_870 & 0xffU) == 1U && (r870 & 0xffU) == 0U) {
				dac_dumped = 1;
				pr_info("econet_dmt_open: M35O_DAC_ON t=%ums a00=%08x a04=%08x a14=%08x a18=%08x a34=%08x a64=%08x a68=%08x ac8=%08x acc=%08x 888=%08x 8c4=%08x\n",
					ms,
					ioread32(g_hw.dmt_base + 0x0a00U),
					ioread32(g_hw.dmt_base + 0x0a04U),
					ioread32(g_hw.dmt_base + 0x0a14U),
					ioread32(g_hw.dmt_base + 0x0a18U),
					ioread32(g_hw.dmt_base + 0x0a34U),
					ioread32(g_hw.dmt_base + 0x0a64U),
					ioread32(g_hw.dmt_base + 0x0a68U),
					ioread32(g_hw.dmt_base + 0x0ac8U),
					ioread32(g_hw.dmt_base + 0x0accU),
					ioread32(g_hw.dmt_base + 0x0888U),
					ioread32(g_hw.dmt_base + 0x08c4U));
				if (!tbl_dumped) {
					tbl_dumped = 1;
					m35o_dump_rx_tbl_soc_ro("DAC_ON");
				}
			}
			p_mode = mode; p_a08 = a08; p_a0c = a0c;
			p_a28 = a28; p_a2c = a2c; p_ac0 = ac0;
			p_c38 = c38; p_870 = r870; p_500 = r500;
			p_800 = r800; p_410 = r410; p_944 = r944;
		}

		/* VDSL2 fazinda DAC acilmadan once ve acilirken c20/c24 SOC akisini yakala */
		if (is_vdsl && soc_ev < 80 && (a0c & 0xffffU) != 0x0202U && (a0c & 0xffffU) != 0x0000U) {
			u32 sym = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK;

			if (sym != last_sym) {
				u32 c20 = ioread32(g_hw.dmt_base + 0x0c20U);
				u32 c24 = ioread32(g_hw.dmt_base + 0x0c24U);
				u8 b0 = (u8)(c20 & 0xffU);
				u8 b1 = (u8)((c20 >> 8) & 0xffU);
				bool interesting = (soc_ev < 6) ||
						   (b0 == b1 && b0 != 0x7eU && b0 != 0x81U && b0 != 0x00U && b0 != 0xffU);

				last_sym = sym;
				if (interesting) {
					pr_info("econet_dmt_open: M35O_SOC[%02d] t=%ums sym=%u a08=%02x a0c=%04x 870=%02x c20=%08x c24=%08x c30=%08x\n",
						soc_ev, ms, sym, a08 & 0xffU, a0c & 0xffffU,
						r870 & 0xffU, c20, c24,
						ioread32(g_hw.dmt_base + 0x0c30U));
					soc_ev++;
				}
			}
		}

		if (is_vdsl && !dac_dumped)
			usleep_range(150, 250);
		else
			msleep(2);
	}
	pr_info("econet_dmt_open: M35O_DONE vdsl=%d reg_ev=%d soc_ev=%d tbl=%d dac=%d\n",
		vdsl_seen, reg_ev, soc_ev, tbl_dumped, dac_dumped);
}


/*
 * AP modem (hatsiz) guvenlik kapisi: M35r tum DMT kayit yazimlarinin PBUS kilidi
 * yapmadigini canli EN751221 donaniminda dogrular (DAC kapali, IRQ acmadan).
 */
static void m35r_run_dry_regtest(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc;

	pr_info("econet_dmt_open: M35R_DRY_START\n");
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35R_DRY_ENTER rc=%d p10=%u p5d=%u/%u 002c=%08x a00=%08x a2c=%08x c28=%08x\n",
		rc, p10_diff, p5d_ok, p5d_err,
		ioread32(g_hw.dmt_base + 0x002cU),
		ioread32(g_hw.dmt_base + 0x0a00U),
		ioread32(g_hw.dmt_base + 0x0a2cU),
		ioread32(g_hw.dmt_base + 0x0c28U));
	if (rc)
		return;

	iowrite8(1U, g_hw.dmt_base + 0x0873U);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(4U, g_hw.dmt_base + 0x0c39U);
	(void)ecnt_vdsl_hw_read_diag_ram(&g_hw, 141U);

	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);
	udelay(500);
	iowrite16(0xfe9fU, g_hw.dmt_base + 0x0ac6U);
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U);
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
	ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
	iowrite8(1U, g_hw.dmt_base + 0x0909U); /* HwTeqSetDvgaTrain(1) */
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0909U); /* HwTeqSetDvgaTrain(0) */
	pr_info("econet_dmt_open: M35R_DRY_CHDLY fsm=%u chdly=%08x dvga=%08x\n",
		chdly_fsm, chdly_idx, ioread32(g_hw.dmt_base + 0x0954U));

	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(1U, g_hw.dmt_base + 0x0a05U);
	iowrite8(1U, g_hw.dmt_base + 0x0a06U);
	iowrite8(1U, g_hw.dmt_base + 0x0a07U);
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0a05U);
	iowrite8(0U, g_hw.dmt_base + 0x0a06U);
	iowrite8(0U, g_hw.dmt_base + 0x0a07U);
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0ac2U);
	msleep(5);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(7U, g_hw.dmt_base + 0x0c38U);
	iowrite8(1U, g_hw.dmt_base + 0x0c39U);
	iowrite16(0x0ab3U, g_hw.dmt_base + 0x0c3aU);
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(1U, g_hw.dmt_base + 0x0c39U);

	/* TX yolunu da test et sonra DAC kapat (HwSymGenFlushInitFifo + HwSymGenBreakState dahil) */
	iowrite8(1U, g_hw.dmt_base + 0x0800U);
	ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 5120U, 1U);
	iowrite8(1U, g_hw.dmt_base + 0x0517U); /* HwSymGenFlushInitFifo */
	iowrite8(1U, g_hw.dmt_base + 0x050bU); /* HwSymGenBreakState */
	iowrite8(1U, g_hw.dmt_base + 0x0873U);
	pr_info("econet_dmt_open: M35R_DRY_PASS a08=%08x a0c=%08x c30=%08x c38=%08x 002c=%08x\n",
		ioread32(g_hw.dmt_base + 0x0a08U),
		ioread32(g_hw.dmt_base + 0x0a0cU),
		ioread32(g_hw.dmt_base + 0x0c30U),
		ioread32(g_hw.dmt_base + 0x0c38U),
		ioread32(g_hw.dmt_base + 0x002cU));
}

/*
 * M35r: Stok m35r_stock_xray.txt + m35q_stock_showtime_ro.txt birebir R[002..017]
 *   - RxCp=640, RxCe=0, RxBeta=0 (0x002c=0x02800000, 0x0024=0)
 *   - AutoTrnPatGen=0, PllActFeqFilt=0, Pilot1=64, RvbPrbs=0x108/9, GenericScramb=0x500
 *   - RvbMatchType=1 (c30=80140001), 32 SOC tones (c20+c24)
 *   - Gercek ChDly (~0x01028003), P=4 OpMode=2/2 -> HoldOver=0 -> OpMode=1/1 -> P=8 SOC
 *   - O-SIGNATURE (0x01, FCS OK) alinirsa aninda stok R[012..017] R-P-CD1 + R-MSG1 TX!
 */
static void m35r_run_vdsl2_stock_cd1(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, hit_ms = -1, n;
	static struct ecnt_vdsl2_soc_rx s_rx;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35R_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35R_ENTER rc=%d p10=%u p5d=%u/%u 002c=%08x a00=%08x a2c=%08x c28=%08x\n",
		rc, p10_diff, p5d_ok, p5d_err,
		ioread32(g_hw.dmt_base + 0x002cU),
		ioread32(g_hw.dmt_base + 0x0a00U),
		ioread32(g_hw.dmt_base + 0x0a2cU),
		ioread32(g_hw.dmt_base + 0x0c28U));
	if (rc)
		return;

	/* 1) Gercek O-P-CD1 enerjisini yakala (eski GHS/AFE gecis peak'ini once temizle!) */
	iowrite8(1U, g_hw.dmt_base + 0x0873U);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(4U, g_hw.dmt_base + 0x0c39U);
	ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	(void)ioread32(g_hw.dmt_base + 0x0808U); /* read-to-clear eski GHS peak */
	msleep(20);
	(void)ioread32(g_hw.dmt_base + 0x0808U);
	{
		int consec = 0;
		u32 last_afe = 0U, last_p173 = 0U;

		for (it = 0; it < 400; it++) {
			msleep(5);
			last_afe = ioread32(g_hw.dmt_base + 0x0808U);
			last_p173 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 141U);
			if ((last_afe & 0xffffU) > 0x0c00U && last_p173 > 0x20000U) {
				consec++;
				if (consec >= 2) {
					hit_ms = 20 + (it + 1) * 5;
					break;
				}
			} else {
				consec = 0;
			}
		}
		pr_info("econet_dmt_open: M35R_CD1_HIT hit_ms=%d consec=%d afe=%08x p173=%08x\n",
			hit_ms, consec, last_afe, last_p173);
	}

	/* 2) task-199/211 (12/12, 107/107 OK!) birebir RX hizalamasi: a08=08 iken 1x ChDly + DVGA */
	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);
	udelay(500);
	iowrite16(0xfe9fU, g_hw.dmt_base + 0x0ac6U);
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U);
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
	ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
	iowrite8(1U, g_hw.dmt_base + 0x0909U); /* HwTeqSetDvgaTrain(1) */
	msleep(10);
	iowrite8(0U, g_hw.dmt_base + 0x0909U); /* HwTeqSetDvgaTrain(0) */

	/* 3) Stok Vdsl2RQuiet1 (+0xdd0..+0x540) sembol-hizali FEQ egitimi!
	 *    sym0+0:  a08=08, a0c=0000 iken InitFeqCoeffStepSizeRam(1) + UCalc(1)
	 *    sym0+22: TrnPatGen(4)
	 *    sym0+32: UCalc(0) (0x0a05 self-clearing mi logla)
	 *    sym0+33+: (cur_sym % 40) in {6,7,8,9} penceresinde OpMode(2, 2)!
	 *    sym0+282: HoldOver(0)
	 *    sym0+382: OpMode(1, 1) + DiagMode(1, avg=7, 0x0ab3)
	 *    sym0+894: DiagMode(0) -> sym0+929: TrnPatGen(8), DiagMode(1, avg=0)
	 */
	{
		u32 prev_hw = ioread32(g_hw.dmt_base + 0x0c34U) & 0x1ffU;
		u32 sym0_hw = prev_hw;
		u32 delta = 0U, cur_hw = prev_hw, op2_hw = 0U, op2_delta = 0U;
		u8 a05_after = 0U;
		bool did_p4 = false, did_u0 = false, did_op2 = false;
		bool did_ho0 = false, did_op1 = false, did_d0 = false;
		int loops = 0, k_chk, eq4_ok = 0;

		/* Stok R[004]->R[005]: OpMode=0/0, P=4, Init+UCalc=1 (60 sembol = 15ms!) -> mod40 in {6..9} OpMode=2/2! */
		iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
		iowrite8(1U, g_hw.dmt_base + 0x0a05U); /* HwFeqInitFeqCoeffStepSizeRam(1) */
		iowrite8(1U, g_hw.dmt_base + 0x0a07U); /* HwFeqUCalc(1, 0x0700) */
		iowrite8(1U, g_hw.dmt_base + 0x0a06U); /* HwFeqUCalc(1, 0x3000) */
		did_p4 = true;

		while (delta < 960U && loops < 12000) {
			u32 step_d;

			udelay(100);
			loops++;
			cur_hw = ioread32(g_hw.dmt_base + 0x0c34U) & 0x1ffU;
			step_d = (cur_hw - prev_hw) & 0x1ffU;
			if (step_d > 0U && step_d < 100U) {
				delta += step_d;
				prev_hw = cur_hw;
			}
			if (!did_u0 && delta >= 60U) {
				a05_after = ioread8(g_hw.dmt_base + 0x0a05U);
				iowrite8(0U, g_hw.dmt_base + 0x0a05U);
				iowrite8(0U, g_hw.dmt_base + 0x0a07U);
				iowrite8(0U, g_hw.dmt_base + 0x0a06U);
				did_u0 = true;
			}
			if (!did_op2 && delta >= 61U) {
				u32 mod40 = cur_hw % 40U;
				if ((mod40 >= 6U && mod40 <= 9U) || delta >= 110U) {
					iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
					iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
					op2_hw = cur_hw;
					op2_delta = delta;
					did_op2 = true;
				}
			}
			if (!did_ho0 && delta >= 300U) {
				iowrite8(0U, g_hw.dmt_base + 0x0ac2U);
				did_ho0 = true;
			}
			if (!did_op1 && delta >= 420U) {
				iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
				iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
				iowrite8(7U, g_hw.dmt_base + 0x0c38U);
				iowrite8(1U, g_hw.dmt_base + 0x0c39U);
				iowrite16(0x0ab3U, g_hw.dmt_base + 0x0c3aU);
				did_op1 = true;
			}
			if (!did_d0 && delta >= 925U) {
				iowrite8(0U, g_hw.dmt_base + 0x0c39U);
				did_d0 = true;
			}
		}
		iowrite8(8U, g_hw.dmt_base + 0x0a0bU);      /* HwFeqTrnPatGen(8) -> SOC RX! */
		iowrite8(0U, g_hw.dmt_base + 0x0c38U);      /* HwDiagSetAvgFactorSel(0) -> sb */
		iowrite8(1U, g_hw.dmt_base + 0x0c39U);      /* HwDiagSetDiagMode(1) -> sb */
		msleep(5);

		for (k_chk = 0; k_chk < 12; k_chk++) {
			u32 cw = ioread32(g_hw.dmt_base + 0x0c20U);
			u8 b0 = (u8)(cw & 0xffU);
			u8 b1 = (u8)((cw >> 8) & 0xffU);
			u8 b2 = (u8)((cw >> 16) & 0xffU);
			u8 b3 = (u8)((cw >> 24) & 0xffU);
			if (b0 == b1 && b1 == b2 && b2 == b3)
				eq4_ok++;
			udelay(500);
		}
		pr_info("econet_dmt_open: M35R_P8_START sym0=%u op2=%u(d=%u,m40=%u) end_d=%u a05=%u eq4=%d/12 fsm=%u chdly=%08x teq920=%08x dvga=%08x ac0=%08x ac4=%08x a08=%08x a0c=%08x a10=%08x a2c=%08x c20=%08x c24=%08x c30=%08x\n",
			sym0_hw, op2_hw, op2_delta, op2_hw % 40U, delta, a05_after,
			eq4_ok, chdly_fsm, chdly_idx,
			ioread32(g_hw.dmt_base + 0x0920U),
			ioread32(g_hw.dmt_base + 0x0954U),
			ioread32(g_hw.dmt_base + 0x0ac0U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0a08U),
			ioread32(g_hw.dmt_base + 0x0a0cU),
			ioread32(g_hw.dmt_base + 0x0a10U),
			ioread32(g_hw.dmt_base + 0x0a2cU),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			ioread32(g_hw.dmt_base + 0x0c30U));
		pr_info("econet_dmt_open: M35R_FEQ_DUMP a14=%08x a18=%08x a34=%08x a5c=%08x a60=%08x a64=%08x a68=%08x a6c=%08x a7c=%08x\n",
			ioread32(g_hw.dmt_base + 0x0a14U),
			ioread32(g_hw.dmt_base + 0x0a18U),
			ioread32(g_hw.dmt_base + 0x0a34U),
			ioread32(g_hw.dmt_base + 0x0a5cU),
			ioread32(g_hw.dmt_base + 0x0a60U),
			ioread32(g_hw.dmt_base + 0x0a64U),
			ioread32(g_hw.dmt_base + 0x0a68U),
			ioread32(g_hw.dmt_base + 0x0a6cU),
			ioread32(g_hw.dmt_base + 0x0a7cU));
	}

	/* 4) IRQ-19 ile canli ring-buffer SOC dinleme: ILK FCS OK O-SIGNATURE geldigi an hemen TX'e gec! */
	ecnt_vdsl2_soc_rx_init(&s_rx);
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_ring_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_vdsl_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	{
		int rpos = 0, step, osig_ms = -1, rx_retry = 0;

		for (step = 0; step < 80; step++) {
			int wpos, k;

			msleep(50);
			wpos = atomic_read(&g_irq_vdsl_soc_count);
			if (wpos - rpos > (int)ECNT_VDSL_SOC_CAP)
				rpos = wpos - (int)ECNT_VDSL_SOC_CAP;
			for (k = rpos; k < wpos; k++) {
				u32 w = g_irq_vdsl_soc_c20[k & (ECNT_VDSL_SOC_CAP - 1U)];
				u8 b[4] = {
					(u8)(w & 0xffU),
					(u8)((w >> 8) & 0xffU),
					(u8)((w >> 16) & 0xffU),
					(u8)((w >> 24) & 0xffU),
				};
				bool ok = false;
				u8 v = ecnt_vdsl2_soc_vote4(b, &ok);

				if (ok)
					ecnt_vdsl2_soc_rx_push(&s_rx, v);
			}
			rpos = wpos;
			if (s_rx.ok_count > 0U) {
				osig_ms = (step + 1) * 50;
				break;
			}
			/* Faz kaymasi algilanirsa (bad>=2, ok=0) 1 kez IT_D=0/IT_P=1 ile hizli yeniden egit */
			if (rx_retry == 0 && step >= 10 && s_rx.bad_fcs_count >= 2U) {
				rx_retry = 1;
				pr_info("econet_dmt_open: M35R_RX_RETRY step=%d bad=%u -> P=4 UCalc+IT_D=0\n",
					step, s_rx.bad_fcs_count);
				g_irq_vdsl_soc_armed = false;
				g_irq_vdsl_ring_mode = false;
				iowrite8(1U, g_hw.dmt_base + 0x0ac2U);
				iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
				iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
				iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
				iowrite8(1U, g_hw.dmt_base + 0x0a05U);
				iowrite8(1U, g_hw.dmt_base + 0x0a07U);
				iowrite8(1U, g_hw.dmt_base + 0x0a06U);
				msleep(15);
				iowrite8(0U, g_hw.dmt_base + 0x0a05U);
				iowrite8(0U, g_hw.dmt_base + 0x0a07U);
				iowrite8(0U, g_hw.dmt_base + 0x0a06U);
				msleep(45);
				iowrite8(0U, g_hw.dmt_base + 0x0ac2U);
				msleep(35);
				iowrite8(0U, g_hw.dmt_base + 0x0a0fU); /* IT_D=0: O-IDLE data-directed bozulmasini kes */
				iowrite8(1U, g_hw.dmt_base + 0x0a0eU); /* IT_P=1 */
				iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
				iowrite8(0U, g_hw.dmt_base + 0x0c38U);
				iowrite8(1U, g_hw.dmt_base + 0x0c39U);
				msleep(5);
				ecnt_vdsl2_soc_rx_init(&s_rx);
				atomic_set(&g_irq_vdsl_soc_count, 0);
				m35i_reset_hist();
				g_irq_vdsl_soc_last_sym = -1;
				rpos = 0;
				g_irq_vdsl_ring_mode = true;
				g_irq_vdsl_soc_armed = true;
			}
		}
		g_irq_vdsl_soc_armed = false;
		g_irq_vdsl_ring_mode = false;
		n = atomic_read(&g_irq_vdsl_soc_count);
		pr_info("econet_dmt_open: M35R_VOTE4_SOC t=%dms retry=%d syms=%d fl=%u ok=%u bad=%u ok_cnt=%u\n",
			osig_ms, rx_retry, n, s_rx.flags_seen, s_rx.fcs_ok_count, s_rx.bad_fcs_count, s_rx.ok_count);
		if (s_rx.ok_count == 0U) {
			m35i_dump_phase("M35R_RX_FAIL", 0);
			m35j_dump_seq("M35R_RX", n > 64 ? 64 : n);
		}
	}

	/* 5) O-SIGNATURE alindiysa ayristir + tam paketi dok + 3-kademe R-P-CD1 + R-MSG1 TX! */
	if (s_rx.ok_count > 0U) {
		static struct ecnt_vdsl2_osig_info osig;
		static u8 msg_body[256], raw_buf[512];
		const struct ecnt_vdsl2_osig_info *osig_ptr = NULL;
		size_t body_len, raw_len, off;
		u8 first_id = (s_rx.ok_lens[0] >= 3U) ? s_rx.ok_frames[0][2] : 0xffU;
		int p;

		pr_info("econet_dmt_open: M35R_OSIG_OK! ok=%u len0=%zu id=0x%02x (%s) -> STARTING R-P-CD1 + R-MSG1 TX!\n",
			s_rx.ok_count, s_rx.ok_lens[0], first_id,
			ecnt_vdsl2_soc_msg_name(first_id));
		for (off = 0U; off < s_rx.ok_lens[0]; off += 16U) {
			size_t rem = s_rx.ok_lens[0] - off;
			if (rem > 16U)
				rem = 16U;
			pr_info("econet_dmt_open: M35R_OSIG_HEX[%03zu] %*ph\n",
				off, (int)rem, s_rx.ok_frames[0] + off);
		}

		memset(&osig, 0, sizeof(osig));
		if (first_id == VDSL2_SOC_MSG_O_SIGNATURE) {
			int prc = ecnt_vdsl2_parse_o_signature(s_rx.ok_frames[0],
							       s_rx.ok_lens[0], &osig);
			if (prc == 0 && osig.valid) {
				osig_ptr = &osig;
				pr_info("econet_dmt_open: M35R_OSIG_PARSE rev=%u us_bands=%u us_bp=%u upbo=%u max_psd_ds=%u max_atp_us=%u\n",
					osig.rev, osig.n_us_bands, osig.n_us_psd_bp,
					osig.n_upbo, osig.max_nom_psd_ds, osig.max_nom_atp_us);
			} else {
				pr_info("econet_dmt_open: M35R_OSIG_PARSE_FALLBACK rc=%d valid=%d -> 15BP default\n",
					prc, osig.valid);
			}
		} else {
			pr_info("econet_dmt_open: M35R_OSIG_UNEXPECTED_ID id=0x%02x -> 15BP default\n",
				first_id);
		}

		/* Stage 0: lin=5120, UPBO=1, kl0=100 (10.0 dB), 0x7e'siz raw HDLC */
		body_len = ecnt_vdsl2_build_r_msg1_from_osig(osig_ptr, 100U, 495U, true,
							     0xe0U, 320U,
							     msg_body, sizeof(msg_body));
		raw_len = ecnt_vdsl2_soc_hdlc_encode_raw(msg_body, body_len,
							 raw_buf, sizeof(raw_buf));
		pr_info("econet_dmt_open: M35R_RMSG1 stage=0 upbo=1 kl0=100 body=%zu raw=%zu hex=%*ph\n",
			body_len, raw_len, (int)(raw_len > 32U ? 32U : raw_len), raw_buf);

		/* Stok R[012] + R[016]: 800=01, a2e=502(0x01f6), lin_gain=5120, BreakState -> e1820015! */
		iowrite8(1U, g_hw.dmt_base + 0x0800U);
		iowrite16(502U, g_hw.dmt_base + 0x0a2eU); /* HwFeqSetPilot1Index(502) -> sh (stok R[016]) */
		ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 5120U, 1U);
		iowrite8(1U, g_hw.dmt_base + 0x0517U); /* HwSymGenFlushInitFifo */
		iowrite8(1U, g_hw.dmt_base + 0x050bU); /* HwSymGenBreakState -> 4095 QUIET'i ANINDA kes! */
		udelay(500);
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_hal_symgen_flush_data_fifo(&g_hw);
		ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 2048U,
						 false, true, 3U, true);
		msleep(20);
		pr_info("econet_dmt_open: M35R_TX_INIT 500=%08x 0028=%08x 0404=%08x 0408=%08x 0530=%08x 0894=%08x afe=%08x\n",
			ioread32(g_hw.dmt_base + 0x0500U),
			ioread32(g_hw.dmt_base + 0x0028U),
			ioread32(g_hw.dmt_base + 0x0404U),
			ioread32(g_hw.dmt_base + 0x0408U),
			ioread32(g_hw.dmt_base + 0x0530U),
			ioread32(g_hw.dmt_base + 0x0894U),
			ioread32(g_hw.dmt_base + 0x0808U));

		/* Stok R[012..016]: 480ms R-P-CD1 IDLE sonrasi 3-kademe R-MSG1 TX (her kademe 2.5s) */
		msleep(480);
		{
			static struct ecnt_vdsl2_soc_rx live_rx;
			static u8 burst_buf[256];
			int rpos = 0, osig_cnt = 0, other_cnt = 0, last_osig_p = 0;
			int burst_len = 0, burst_t = -1, sync_t = -1;
			int tx_stage = 0;
			bool tx_won = false;
			u32 sync_c30 = 0U;

			ecnt_vdsl2_soc_rx_init(&live_rx);
			atomic_set(&g_irq_count, 0);
			atomic_set(&g_irq_vdsl_soc_count, 0);
			m35i_reset_hist();
			g_irq_vdsl_soc_last_sym = -1;
			g_irq_vdsl_ring_mode = true;
			g_irq_vdsl_soc_armed = true;

			for (p = 0; p < 160; p++) {
				int wpos, k;
				u32 cur_c30;

				/* OSIG >600ms durduysa kademe degistirme; stok protokol geregi R-MSG1 tekrarini koruyup O-UPDATE/SYNCHRO1 dinle */
				if (!tx_won && osig_cnt > 0 && p >= 14 && (p - last_osig_p) >= 12) {
					tx_won = true;
					pr_info("econet_dmt_open: M35R_TX_WIN stage=%d t=%dms osig_total=%d oth=%d c30=%08x afe=%08x\n",
						tx_stage, (p + 1) * 50, osig_cnt, other_cnt,
						ioread32(g_hw.dmt_base + 0x0c30U),
						ioread32(g_hw.dmt_base + 0x0808U));
				}

				/* Kademe gecisleri (sadece DSLAM hala OSIG tekrariyorsa!) */
				if (!tx_won && p == 50 && osig_cnt >= 3 && other_cnt == 0) {
					tx_stage = 1;
					/* Stage 1: lin=3072, UPBO=1, kl0=18 (kl0=0 clamp), raw R-MSG1 */
					body_len = ecnt_vdsl2_build_r_msg1_from_osig(osig_ptr, 18U, 495U, true,
										     0xe0U, 320U,
										     msg_body, sizeof(msg_body));
					raw_len = ecnt_vdsl2_soc_hdlc_encode_raw(msg_body, body_len,
										 raw_buf, sizeof(raw_buf));
					ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 3072U, 1U);
					iowrite8(1U, g_hw.dmt_base + 0x0517U);
					iowrite8(1U, g_hw.dmt_base + 0x050bU);
					udelay(300);
					ecnt_hal_symgen_clr_fifo(&g_hw);
					ecnt_hal_symgen_flush_data_fifo(&g_hw);
					ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 1800U,
									 false, true, 3U, true);
					last_osig_p = p;
					pr_info("econet_dmt_open: M35R_TX_STAGE stage=1 lin=3072 upbo=1 kl0=18 body=%zu raw=%zu 0404=%08x 0894=%08x afe=%08x\n",
						body_len, raw_len,
						ioread32(g_hw.dmt_base + 0x0404U),
						ioread32(g_hw.dmt_base + 0x0894U),
						ioread32(g_hw.dmt_base + 0x0808U));
				} else if (!tx_won && p == 100 && osig_cnt >= 6 && other_cnt == 0) {
					tx_stage = 2;
					/* Stage 2: lin=4096, UPBO=0, raw R-MSG1 */
					body_len = ecnt_vdsl2_build_r_msg1_from_osig(osig_ptr, 100U, 495U, false,
										     0xe0U, 320U,
										     msg_body, sizeof(msg_body));
					raw_len = ecnt_vdsl2_soc_hdlc_encode_raw(msg_body, body_len,
										 raw_buf, sizeof(raw_buf));
					ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 4096U, 1U);
					iowrite8(1U, g_hw.dmt_base + 0x0517U);
					iowrite8(1U, g_hw.dmt_base + 0x050bU);
					udelay(300);
					ecnt_hal_symgen_clr_fifo(&g_hw);
					ecnt_hal_symgen_flush_data_fifo(&g_hw);
					ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 1800U,
									 false, true, 3U, true);
					last_osig_p = p;
					pr_info("econet_dmt_open: M35R_TX_STAGE stage=2 lin=4096 upbo=0 body=%zu raw=%zu 0404=%08x 0894=%08x afe=%08x\n",
						body_len, raw_len,
						ioread32(g_hw.dmt_base + 0x0404U),
						ioread32(g_hw.dmt_base + 0x0894U),
						ioread32(g_hw.dmt_base + 0x0808U));
				}

				if (raw_len > 0U && (p % 10) == 0 && ecnt_hal_symgen_free_state_size(&g_hw) >= 4) {
					ecnt_vdsl_hw_tx_soc_frame(&g_hw, raw_buf,
								  (u16)raw_len,
								  (u16)raw_len, 10U);
					ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 1800U,
									 false, true, 0U, true);
				}
				msleep(50);
				cur_c30 = ioread32(g_hw.dmt_base + 0x0c30U);
				if (sync_t < 0 && (cur_c30 & 0x0000000eU)) {
					sync_t = (p + 1) * 50;
					sync_c30 = cur_c30;
				}
				wpos = atomic_read(&g_irq_vdsl_soc_count);
				if (wpos - rpos > (int)ECNT_VDSL_SOC_CAP)
					rpos = wpos - (int)ECNT_VDSL_SOC_CAP;
				for (k = rpos; k < wpos; k++) {
					u32 w = g_irq_vdsl_soc_c20[k & (ECNT_VDSL_SOC_CAP - 1U)];
					u8 b[4] = {
						(u8)(w & 0xffU),
						(u8)((w >> 8) & 0xffU),
						(u8)((w >> 16) & 0xffU),
						(u8)((w >> 24) & 0xffU),
					};
					bool ok = false;
					u8 v = ecnt_vdsl2_soc_vote4(b, &ok);

					if (tx_won && v != 0x7eU) {
						if (burst_t < 0)
							burst_t = (p + 1) * 50;
						if (burst_len < (int)sizeof(burst_buf))
							burst_buf[burst_len++] = ok ? v : b[0];
					}
					if (ok && ecnt_vdsl2_soc_rx_push(&live_rx, v) > 0) {
						if (live_rx.ok_count > 0U) {
							u8 idx_f = live_rx.ok_count - 1U;
							size_t flen = live_rx.ok_lens[idx_f];
							u8 mid = (flen >= 3U) ? live_rx.ok_frames[idx_f][2] : 0xffU;
							if (mid == VDSL2_SOC_MSG_O_SIGNATURE) {
								if (tx_won) {
									tx_won = false;
									pr_info("econet_dmt_open: M35R_TX_WIN_RESET t=%dms OSIG resumed -> stage transitions re-enabled\n",
										(p + 1) * 50);
								}
								osig_cnt++;
								last_osig_p = p;
								if (osig_cnt <= 2)
									pr_info("econet_dmt_open: M35R_LIVE_RX t=%dms OSIG#%d len=%zu c30=%08x afe=%08x\n",
										(p + 1) * 50, osig_cnt, flen, cur_c30,
										ioread32(g_hw.dmt_base + 0x0808U));
							} else {
								other_cnt++;
								pr_info("econet_dmt_open: M35R_LIVE_RX t=%dms MSG=0x%02x(%s) len=%zu hex=%*ph c30=%08x afe=%08x\n",
									(p + 1) * 50, mid, ecnt_vdsl2_soc_msg_name(mid), flen,
									(int)(flen > 48 ? 48 : flen), live_rx.ok_frames[idx_f],
									cur_c30, ioread32(g_hw.dmt_base + 0x0808U));
							}
							live_rx.ok_count = 0U;
						}
					}
				}
				rpos = wpos;
				if ((p % 10) == 9) {
					pr_info("econet_dmt_open: M35R_TICK s=%d t=%dms syms=%d fl=%u ok=%u bad=%u osig=%d oth=%d c30=%08x afe=%08x 894=%08x 500=%08x\n",
						tx_stage, (p + 1) * 50, wpos, live_rx.flags_seen,
						live_rx.fcs_ok_count, live_rx.bad_fcs_count,
						osig_cnt, other_cnt, cur_c30,
						ioread32(g_hw.dmt_base + 0x0808U),
						ioread32(g_hw.dmt_base + 0x0894U),
						ioread32(g_hw.dmt_base + 0x0500U));
				}
			}
			g_irq_vdsl_soc_armed = false;
			g_irq_vdsl_ring_mode = false;
			n = atomic_read(&g_irq_vdsl_soc_count);
			pr_info("econet_dmt_open: M35R_BURST won=%d stage=%d t=%dms len=%d sync_t=%dms sync_c30=%08x\n",
				tx_won ? 1 : 0, tx_stage, burst_t, burst_len, sync_t, sync_c30);
			for (off = 0U; off < (size_t)burst_len && off < 128U; off += 16U) {
				size_t rem = (size_t)burst_len - off;
				if (rem > 16U)
					rem = 16U;
				pr_info("econet_dmt_open: M35R_BURST[%03zu] %*ph\n",
					off, (int)rem, burst_buf + off);
			}
			m35i_dump_phase("M35R_TXON_5S", 0);
		}
	}

	g_irq_vdsl_watch_mode = false;
	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35R_DONE irq=%d afe=%08x ac4=%08x c30=%08x\n",
		atomic_read(&g_irq_count),
		ioread32(g_hw.dmt_base + 0x0808U),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0c30U));
}

static void m35n_run_vdsl2_early_tx(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int rc, it, tr, n, p;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35N_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35N_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	/* 1) Gercek O-P-CD1 enerjisini 5ms adimla yakala */
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* DAC kapali */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U);
	for (it = 0; it < 200; it++) {
		u32 afe, p173;

		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		msleep(5);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		p173 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 141U);
		if ((afe & 0xffffU) > 0x2000U && p173 > 0x20000U)
			break;
	}
	pr_info("econet_dmt_open: M35N_CD1_HIT t=%dms\n", (it + 1) * 5);

	/* 2) En hizli sekilde chdly=01000003 + HO1_FE9B + T4_W8_D1 (~70ms icinde!) */
	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);
	udelay(500);
	iowrite16(0xfe9bU, g_hw.dmt_base + 0x0ac6U);
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U); /* HoldOver=1, sabit 0xfe9b */
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);

	for (tr = 0; tr < 4; tr++) {
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(3);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		if (chdly_idx == 0x01000003U || (chdly_idx & 0x00ffff00U) == 0U)
			break;
	}

	iowrite32(0x00000500U, g_hw.dmt_base + 0x0a64U);
	iowrite8(11U, g_hw.dmt_base + 0x0a6bU);
	iowrite32(0U, g_hw.dmt_base + 0x0a00U);
	iowrite32(0U, g_hw.dmt_base + 0x0a04U);
	iowrite32(0U, g_hw.dmt_base + 0x0a08U);
	iowrite32(0U, g_hw.dmt_base + 0x0a0cU);
	iowrite32(0U, g_hw.dmt_base + 0x0a10U);
	iowrite8(1U, g_hw.dmt_base + 0x0a01U);
	iowrite8(1U, g_hw.dmt_base + 0x0a2bU); /* HwFeqPllActFeqFilt(1) */
	iowrite8(4U, g_hw.dmt_base + 0x0a37U);
	iowrite8(0U, g_hw.dmt_base + 0x0a35U);
	iowrite8(0U, g_hw.dmt_base + 0x0a36U);
	iowrite8(0U, g_hw.dmt_base + 0x0a29U);
	iowrite16(128U, g_hw.dmt_base + 0x0a2eU);
	iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
	iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU); /* P=4 train */
	iowrite8(1U, g_hw.dmt_base + 0x0a05U);
	iowrite8(1U, g_hw.dmt_base + 0x0a06U);
	iowrite8(1U, g_hw.dmt_base + 0x0a07U);
	msleep(4);
	iowrite8(0U, g_hw.dmt_base + 0x0a05U);
	iowrite8(0U, g_hw.dmt_base + 0x0a06U);
	iowrite8(0U, g_hw.dmt_base + 0x0a07U);
	iowrite8(2U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(2U, g_hw.dmt_base + 0x0a0eU);
	msleep(45); /* ~180 sembol hizli FEQ egitimi */

	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU); /* P=8 SOC watch */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(1U, g_hw.dmt_base + 0x0c39U);
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* TXOFF */

	pr_info("econet_dmt_open: M35N_EARLY_START tr=%d chdly=%08x ac4=%08x c20=%08x\n",
		tr, chdly_idx, ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0c20U));

	/* IRQ-19 ac */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz 1: Erken TXOFF (2 sn) */
	msleep(2000);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("EARLY_TXOFF_2S", 0);
	m35k_scan_soc_buf("EARLY_TXOFF_2S", n);
	m35j_dump_seq("N_OFF", n > 64 ? 64 : n);
	m35m_dump_non7e("EARLY_TXOFF_2S", n);

	/* Faz 2: Kusursuz T4_W8_D1 + HO1_FE9B RX altinda TXON (up=2, gain_exp=1, R-P-COMB1 + R-MSG1, 4 sn) */
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0001U, 0x0000U, 0x08U, 320U, msg_body, sizeof(msg_body));
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len, hdlc_buf, sizeof(hdlc_buf));

	iowrite8(2U, g_hw.dmt_base + 0x0800U); /* up=2 (tasmasiz Showtime TX gucu) */
	ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 1U); /* gain_exp=1 (ro_snap v3: 0x0410=0x00010000) */
	m35f_write_tx_tbl(8192U, 2U); /* bits=2 (4-QAM SOC/CD1) */
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_QUIET_EXIT, 40U, true, true, 0U, true);
	ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 2048U, true, true, 0U, true);

	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_soc_armed = true;
	for (p = 0; p < 20; p++) {
		if (ecnt_hal_symgen_free_state_size(&g_hw) >= 4) {
			if ((p % 4) == 1)
				ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			else if ((p % 4) == 2)
				ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 256U, 512U);
			else
				ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 1024U, false, false, 0U, false);
		}
		msleep(200);
	}
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("CLEAN_RX_TXON_4S", 0);
	m35k_scan_soc_buf("CLEAN_RX_TXON_4S", n);
	m35j_dump_seq("N_ON", n > 64 ? 64 : n);
	m35m_dump_non7e("CLEAN_RX_TXON_4S", n);

	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35N_DONE irq=%d afe=%08x ac4=%08x c30=%08x\n",
		atomic_read(&g_irq_count),
		ioread32(g_hw.dmt_base + 0x0808U),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0c30U));
}

static void m35m_run_vdsl2_chdly_vcxo(void)
{
	u8 p10_diff = 0U;
	u32 p5d_ok = 0U, p5d_err = 0U;
	int rc, it, hit_ms = -1;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35M_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35M_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	iowrite8(1U, g_hw.dmt_base + 0x0873U);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U);
	for (it = 0; it < 150; it++) {
		u32 afe, p173;

		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		msleep(10);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		p173 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 141U);
		if ((afe & 0xffffU) > 0x2000U && p173 > 0x20000U) {
			hit_ms = (it + 1) * 10;
			break;
		}
	}
	pr_info("econet_dmt_open: M35M_CD1_HIT hit_ms=%d\n", hit_ms);

	atomic_set(&g_irq_count, 0);
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz 1: chdly=01000003 + HoldOver=1 + sabit Showtime VCXO 0xff1e + OpMode=1/1 (3 sn) */
	m35m_train_and_watch("HO1_FF1E_11", 0xff1eU, true, 1U, 1U, 3000);

	/* Faz 2: chdly=01000003 + HoldOver=0 + 0xff1e + OpMode=0/1 (stok L413294, 3 sn) */
	m35m_train_and_watch("HO0_FF1E_01", 0xff1eU, false, 0U, 1U, 3000);

	/* Faz 3: chdly=01000003 + HoldOver=1 + sabit 0xfe9b + OpMode=1/1 (2 sn) */
	m35m_train_and_watch("HO1_FE9B_11", 0xfe9bU, true, 1U, 1U, 2000);

	g_irq_vdsl_watch_mode = false;
	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35M_DONE irq=%d ac4=%08x acc=%08x\n",
		atomic_read(&g_irq_count),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0accU));
}

static void m35l_run_vdsl2_osig2(void)
{
	u8 p10_diff = 0U;
	u32 p5d_ok = 0U, p5d_err = 0U;
	int rc, it, hit_ms = -1;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35L_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35L_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	/* 1) RX/TX sticky temizle ve GERCEK O-P-CD1 baslangicini 10ms adimla yakala */
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* DAC kapali */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U); /* DiagMode=3 guc */
	for (it = 0; it < 150; it++) {
		u32 afe, p101, p173;

		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		msleep(10);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		p101 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 69U);  /* tone 101 */
		p173 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 141U); /* tone 173 */
		if (it < 10 || (it % 10) == 0 || ((afe & 0xffffU) > 0x2000U && p173 > 0x20000U)) {
			pr_info("econet_dmt_open: M35L_PWR t=%dms afe=%08x p101=%x p173=%x\n",
				(it + 1) * 10, afe, p101, p173);
		}
		if ((afe & 0xffffU) > 0x2000U && p173 > 0x20000U) {
			hit_ms = (it + 1) * 10;
			break;
		}
	}
	pr_info("econet_dmt_open: M35L_CD1_HIT hit_ms=%d\n", hit_ms);

	/* IRQ-19 altyapisini hazirla */
	atomic_set(&g_irq_count, 0);
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz 1: STOK Vdsl2RQuiet1 (P=4 train -> P=8 watch, DiagMode=1, 3 sn) */
	m35l_feq_train_and_watch("T4_W8_D1", 4U, 8U, 1U, 3000, 128);

	/* Faz 2: Ayni egitimle hemen P=4 watch (2 sn) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	msleep(4);
	{
		int n;

		atomic_set(&g_irq_vdsl_soc_count, 0);
		m35i_reset_hist();
		g_irq_vdsl_soc_last_sym = -1;
		g_irq_vdsl_soc_armed = true;
		msleep(2000);
		g_irq_vdsl_soc_armed = false;
		n = atomic_read(&g_irq_vdsl_soc_count);
		m35i_dump_phase("T4_W4_D0", 0);
		m35k_scan_soc_buf("T4_W4_D0", n);
		m35j_dump_seq("T4_W4_D0", n > 64 ? 64 : n);
	}

	/* Faz 3: P=8 train -> P=4 watch (0x0a2b=1 kilitli PLL ile!, 3 sn) */
	m35l_feq_train_and_watch("T8_W4_D0", 8U, 4U, 0U, 3000, 128);

	/* Faz 4: P=8 train -> P=8 watch (2 sn) */
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
	msleep(4);
	{
		int n;

		atomic_set(&g_irq_vdsl_soc_count, 0);
		m35i_reset_hist();
		g_irq_vdsl_soc_last_sym = -1;
		g_irq_vdsl_soc_armed = true;
		msleep(2000);
		g_irq_vdsl_soc_armed = false;
		g_irq_vdsl_watch_mode = false;
		n = atomic_read(&g_irq_vdsl_soc_count);
		m35i_dump_phase("T8_W8_D0", 0);
		m35k_scan_soc_buf("T8_W8_D0", n);
		m35j_dump_seq("T8_W8_D0", n > 64 ? 64 : n);
	}

	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35L_DONE irq=%d ac4=%08x acc=%08x\n",
		atomic_read(&g_irq_count),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0accU));
}

static void m35k_run_vdsl2_osig(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U, afe0 = 0U;
	int rc, it, s0, n;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35K_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35K_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	/* 1) Kor pencereyi kapat: 5ms adimla ilk O-P-CD1 enerjisini hemen yakala */
	for (it = 0; it < 120; it++) {
		msleep(5);
		afe0 = ioread32(g_hw.dmt_base + 0x0808U);
		if ((afe0 & 0xffffU) > 0x2b00U)
			break;
	}
	pr_info("econet_dmt_open: M35K_PWR it=%d(~%dms) afe=%08x\n", it, it * 5, afe0);

	/* 2) Stok Vdsl2HwPllReset (canli Showtime VCXO init 0xff1e + HoldOver=1) + TEQ ChDly */
	iowrite8(0U, g_hw.dmt_base + 0x0ac3U);      /* HwPll(0) */
	msleep(1);
	iowrite16(0xff1eU, g_hw.dmt_base + 0x0ac6U); /* HwPllSetVcxoInitValue(-226) */
	ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 1U, 1U); /* Enable=1, HoldOver=1, cfg=3 */
	ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
	ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);

	/* 3) Stok Vdsl2RQuiet1 FEQ egitimi: TrnPatGen=4 + OpMode=2/2 + 0x0a2b=1 (HwFeqPllActFeqFilt!) */
	iowrite32(0x00000500U, g_hw.dmt_base + 0x0a64U); /* HwFeqSetMedPrbs(0x0500, 11) */
	iowrite8(11U, g_hw.dmt_base + 0x0a6bU);
	iowrite32(0U, g_hw.dmt_base + 0x0a00U);
	iowrite32(0U, g_hw.dmt_base + 0x0a04U);
	iowrite32(0U, g_hw.dmt_base + 0x0a08U);
	iowrite32(0U, g_hw.dmt_base + 0x0a0cU);
	iowrite32(0U, g_hw.dmt_base + 0x0a10U);
	iowrite8(1U, g_hw.dmt_base + 0x0a01U);      /* HwFeqAutoTrnPatGen(1) */
	iowrite8(1U, g_hw.dmt_base + 0x0a2bU);      /* HwFeqPllActFeqFilt(1) -> 0x0a2b! */
	iowrite8(4U, g_hw.dmt_base + 0x0a37U);      /* HwFeqSetUThreshold(4) */
	iowrite8(0U, g_hw.dmt_base + 0x0a35U);
	iowrite8(0U, g_hw.dmt_base + 0x0a36U);
	iowrite8(0U, g_hw.dmt_base + 0x0a29U);      /* HwFeqSetPilotNum(0) -> 1 pilot */
	iowrite16(128U, g_hw.dmt_base + 0x0a2eU);   /* Pilot1 = 128 */
	iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
	iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);      /* STOK: HwFeqTrnPatGen(4) egitim! */
	iowrite8(1U, g_hw.dmt_base + 0x0a05U);      /* InitFeqCoeffStepSizeRam(1) */
	iowrite8(1U, g_hw.dmt_base + 0x0a06U);      /* UCalc(1, 0x3000) */
	iowrite8(1U, g_hw.dmt_base + 0x0a07U);      /* UCalc(1, 0x0700) */
	msleep(5);
	iowrite8(0U, g_hw.dmt_base + 0x0a05U);
	iowrite8(0U, g_hw.dmt_base + 0x0a06U);
	iowrite8(0U, g_hw.dmt_base + 0x0a07U);
	iowrite8(2U, g_hw.dmt_base + 0x0a0fU);      /* HwFeqSetOpMode(0x0700, 2) */
	iowrite8(2U, g_hw.dmt_base + 0x0a0eU);      /* HwFeqSetOpMode(0x3000, 2) */
	msleep(70);                                 /* ~280 sembol (stok 282) */
	iowrite8(0U, g_hw.dmt_base + 0x0ac2U);      /* HwPllHoldOver(0) */
	msleep(25);                                 /* +100 sembol (stok 382) */

	/* 4) Stok Vdsl2RQuiet1 SOC dinleme: OpMode=1/1, TrnPatGen=8, DiagMode=1, TX DAC kapali */
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);      /* STOK L412976: HwFeqTrnPatGen(8)! */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(1U, g_hw.dmt_base + 0x0c39U);      /* STOK L412952: DiagMode=1 */
	iowrite8(1U, g_hw.dmt_base + 0x0873U);      /* TX DAC kapali */

	pr_info("econet_dmt_open: M35K_TRAINED fsm=%u chdly=%08x ac4=%08x acc=%08x a28=%08x c20=%08x c24=%08x\n",
		chdly_fsm, chdly_idx,
		ioread32(g_hw.dmt_base + 0x0ac4U), ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0a28U),
		ioread32(g_hw.dmt_base + 0x0c20U), ioread32(g_hw.dmt_base + 0x0c24U));

	/* IRQ-19 kesintisiz izleme ac */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz A: Stok P8 + OpMode=1/1 (3 sn) */
	s0 = atomic_read(&g_irq_vdsl_soc_count);
	msleep(3000);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("P8_OP11_3S", s0);
	m35k_scan_soc_buf("P8_OP11", n);
	m35j_dump_seq("K_P8_11", n > 128 ? 128 : n);

	/* Faz B: P8 + OpMode=0/0 (FEQ tamamen donuk, 2 sn) */
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
	msleep(5);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_soc_armed = true;
	s0 = 0;
	msleep(2000);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("P8_OP00_2S", s0);
	m35k_scan_soc_buf("P8_OP00", n);
	m35j_dump_seq("K_P8_00", n > 64 ? 64 : n);

	/* Faz C: P4 + OpMode=1/1 (2 sn) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	msleep(5);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_soc_armed = true;
	s0 = 0;
	msleep(2000);
	g_irq_vdsl_soc_armed = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("P4_OP11_2S", s0);
	m35k_scan_soc_buf("P4_OP11", n);
	m35j_dump_seq("K_P4_11", n > 64 ? 64 : n);

	/* Faz D: P4 + OpMode=0/0 (2 sn) */
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
	msleep(5);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_soc_armed = true;
	s0 = 0;
	msleep(2000);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	n = atomic_read(&g_irq_vdsl_soc_count);
	m35i_dump_phase("P4_OP00_2S", s0);
	m35k_scan_soc_buf("P4_OP00", n);
	m35j_dump_seq("K_P4_00", n > 64 ? 64 : n);

	pr_info("econet_dmt_open: M35K_REGS ac0=%08x ac4=%08x ac8=%08x acc=%08x ad8=%08x adc=%08x a08=%08x a0c=%08x a28=%08x a2c=%08x c30=%08x\n",
		ioread32(g_hw.dmt_base + 0x0ac0U), ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0ac8U), ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0ad8U), ioread32(g_hw.dmt_base + 0x0adcU),
		ioread32(g_hw.dmt_base + 0x0a08U), ioread32(g_hw.dmt_base + 0x0a0cU),
		ioread32(g_hw.dmt_base + 0x0a28U), ioread32(g_hw.dmt_base + 0x0a2cU),
		ioread32(g_hw.dmt_base + 0x0c30U));

	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35K_DONE irq=%d\n", atomic_read(&g_irq_count));
}

static void m35j_run_vdsl2_seq(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, i;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35J_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35J_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}
	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35JLK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35J_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* TX kapali */

	/* 1) P4_11: 512 ardisik sembol (0..511) yakala */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);
	for (i = 0; i < 60 && atomic_read(&g_irq_vdsl_soc_count) < 512; i++)
		msleep(5);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	{
		int n = atomic_read(&g_irq_vdsl_soc_count);

		if (n > 512)
			n = 512;
		pr_info("econet_dmt_open: M35J_P4_N=%d uniq=%u neq4=%u chdly=%08x ac4=%08x\n",
			n, g_irq_vdsl_c20_b0_uniq, g_irq_vdsl_w_neq4, chdly_idx,
			ioread32(g_hw.dmt_base + 0x0ac4U));
		m35j_dump_seq("P4", n);
	}

	/* 2) P8_01: 256 ardisik sembol */
	iowrite8(8U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	msleep(10);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	m35i_reset_hist();
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	for (i = 0; i < 40 && atomic_read(&g_irq_vdsl_soc_count) < 256; i++)
		msleep(5);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	{
		int n = atomic_read(&g_irq_vdsl_soc_count);

		if (n > 256)
			n = 256;
		pr_info("econet_dmt_open: M35J_P8_N=%d uniq=%u neq4=%u ac4=%08x\n",
			n, g_irq_vdsl_c20_b0_uniq, g_irq_vdsl_w_neq4,
			ioread32(g_hw.dmt_base + 0x0ac4U));
		m35j_dump_seq("P8", n);
	}

	/* 3) HwPll + VCXO + DIAG/FEQ register ozeti */
	pr_info("econet_dmt_open: M35J_REGS ac0=%08x ac4=%08x ac8=%08x acc=%08x ad8=%08x adc=%08x a08=%08x a14=%08x a2c=%08x c08=%08x c18=%08x c30=%08x\n",
		ioread32(g_hw.dmt_base + 0x0ac0U), ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0ac8U), ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0ad8U), ioread32(g_hw.dmt_base + 0x0adcU),
		ioread32(g_hw.dmt_base + 0x0a08U), ioread32(g_hw.dmt_base + 0x0a14U),
		ioread32(g_hw.dmt_base + 0x0a2cU), ioread32(g_hw.dmt_base + 0x0c08U),
		ioread32(g_hw.dmt_base + 0x0c18U), ioread32(g_hw.dmt_base + 0x0c30U));

	ecnt_dmt_kick_set(false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35J_DONE\n");
}

static void m35h_snap_tones(u32 out[5])
{
	/* t101, t173, t490 (DS1: seq=t-32), t1300 (DS2: seq=t-1216+828=t-388), t3000 (DS3: seq=t-2793+1574=t-1219) */
	static const u16 seqs[5] = { 69U, 141U, 458U, 912U, 1781U };
	int k;

	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U);
	msleep(16);
	for (k = 0; k < 5; k++)
		out[k] = ecnt_vdsl_hw_read_diag_ram(&g_hw, seqs[k]);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
}

static void m35h_dump_rare(const char *tag, int idx)
{
	int ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
	int i, shown = 0, ucnt = 0;
	u32 uniq[12];
	u16 uniq_c[12];

	if (ev_n > (int)ECNT_VDSL_EV_CAP)
		ev_n = (int)ECNT_VDSL_EV_CAP;
	memset(uniq, 0, sizeof(uniq));
	memset(uniq_c, 0, sizeof(uniq_c));
	for (i = 0; i < ev_n; i++) {
		u32 v = g_irq_vdsl_ev_c20[i];
		int j, found = 0;

		for (j = 0; j < ucnt; j++) {
			if (uniq[j] == v) {
				uniq_c[j]++;
				found = 1;
				break;
			}
		}
		if (!found && ucnt < 12) {
			uniq[ucnt] = v;
			uniq_c[ucnt] = 1U;
			ucnt++;
		}
		/* Bilinen faz gurultusu disindaki nadir degerleri goster */
		if (v != 0x7e7e7e7eU && v != 0x81818181U &&
		    v != 0x17171717U && v != 0xe8e8e8e8U &&
		    v != 0x7f3f775fU && v != 0x15951105U &&
		    v != 0x83038793U && v != 0x16561e36U &&
		    shown < 4) {
			pr_info("econet_dmt_open: M35H_RARE[%s:%d] s=%u c20=%08x c24=%08x\n",
				tag, idx, g_irq_vdsl_ev_idx[i], v, g_irq_vdsl_ev_c24[i]);
			shown++;
		}
	}
	if (ucnt > 0)
		pr_info("econet_dmt_open: M35H_UNIQ[%s:%d] ev=%d u=%d %08x(%u) %08x(%u) %08x(%u) %08x(%u)\n",
			tag, idx, ev_n, ucnt,
			uniq[0], uniq_c[0], uniq[1], uniq_c[1],
			uniq[2], uniq_c[2], uniq[3], uniq_c[3]);
}

static void m35h_reset_watch_stats(void)
{
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;
}

static void m35f_write_tx_tbl(u16 lin_gain, u8 bits);

static void m35h_sample_loop(const char *tag, int steps, bool send_msg,
			     const u8 *hdlc_buf, size_t hdlc_len)
{
	int p;

	for (p = 0; p < steps; p++) {
		u32 sp[5] = { 0 };
		u32 afe, ac4, acc, c30, c20, c24;
		u8 stf;
		u16 dtf;

		if (send_msg) {
			stf = ioread8(g_hw.dmt_base + 0x0507U);
			dtf = ioread16(g_hw.dmt_base + 0x051aU);
			if (stf >= 5U && dtf >= hdlc_len + 4U) {
				(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
				(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf,
								(u16)hdlc_len, 1023U, 512U);
			}
		}
		m35h_reset_watch_stats();
		g_irq_vdsl_watch_mode = true;
		msleep(480);
		g_irq_vdsl_watch_mode = false;
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		ac4 = ioread32(g_hw.dmt_base + 0x0ac4U);
		acc = ioread32(g_hw.dmt_base + 0x0accU);
		c30 = ioread32(g_hw.dmt_base + 0x0c30U);
		c20 = ioread32(g_hw.dmt_base + 0x0c20U);
		c24 = ioread32(g_hw.dmt_base + 0x0c24U);
		m35h_snap_tones(sp);
		pr_info("econet_dmt_open: M35H[%s:%02d] afe=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(%u,%u,%u,%u,%u,%u) t=(%x,%x,%x,%x,%x)\n",
			tag, p, afe, ac4, acc, c30, c20, c24,
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
			sp[0], sp[1], sp[2], sp[3], sp[4]);
		m35h_dump_rare(tag, p);
	}
}

static void m35h_run_vdsl2_ctrl(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	u32 sp_pre[5] = { 0 }, sp_op0[5] = { 0 }, sp_op1[5] = { 0 };
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int rc, it, tr;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35H_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35H_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* Kilitlemeden hemen once op=0/0 altinda gercek spektrum referansi */
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
	m35h_snap_tones(sp_pre);
	pr_info("econet_dmt_open: M35H_TONES[PRE_OP0] t=(%x,%x,%x,%x,%x)\n",
		sp_pre[0], sp_pre[1], sp_pre[2], sp_pre[3], sp_pre[4]);

	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35HLK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35H_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(1U, g_hw.dmt_base + 0x0873U); /* Once TX KAPALI (R-P-QUIET1)! */

	/* IRQ-19 silahla */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = false;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz A: 6.0s TX KAPALI (R-P-QUIET1 kontrolu) */
	m35h_sample_loop("TXOFF", 12, false, NULL, 0);

	/* Faz B: 6.0s TX ACIK (up=2, G8K, bits=0, R-P-COMB1 + SYNCHRO1 + R-MSG1) */
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;
	(void)ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	iowrite8(2U, g_hw.dmt_base + 0x0800U);
	iowrite32(0x000e39f5U, g_hw.dmt_base + 0x0888U);
	iowrite8(0U, g_hw.dmt_base + 0x0411U);
	m35f_write_tx_tbl(8192U, 0U);
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	iowrite8(0U, g_hw.dmt_base + 0x0873U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
					       true, true, 0U, true);
	m35h_sample_loop("TXON_B0", 12, true, hdlc_buf, hdlc_len);

	/* Son kontrol: op=1/1 vs op=0/0 altinda DiagMode=3 gercek sinyal hala var mi? */
	m35h_snap_tones(sp_op1);
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
	m35h_snap_tones(sp_op0);
	pr_info("econet_dmt_open: M35H_TONES[END_OP1] t=(%x,%x,%x,%x,%x) [END_OP0] t=(%x,%x,%x,%x,%x)\n",
		sp_op1[0], sp_op1[1], sp_op1[2], sp_op1[3], sp_op1[4],
		sp_op0[0], sp_op0[1], sp_op0[2], sp_op0[3], sp_op0[4]);

	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35H_DONE total_syms=%d irq=%d\n",
		atomic_read(&g_irq_vdsl_soc_count), atomic_read(&g_irq_count));
}

static void m35g_fft_summary(const char *tag)
{
	u16 t;
	u32 p_lo = 0U, p_mid = 0U, p_hi = 0U, p_ds2 = 0U, p_ds3 = 0U;

	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U); /* DiagMode=3: ortalama guc */
	msleep(20);
	for (t = 100U; t <= 260U; t += 16U)
		p_lo += ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 32U)) >> 4;
	for (t = 400U; t <= 600U; t += 20U)
		p_mid += ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 32U)) >> 4;
	for (t = 650U; t <= 850U; t += 20U)
		p_hi += ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 32U)) >> 4;
	for (t = 1220U; t <= 1940U; t += 72U)
		p_ds2 += ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 828U)) >> 4;
	for (t = 2800U; t <= 3900U; t += 110U)
		p_ds3 += ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 1574U)) >> 4;
	/* SOC RX'e geri don */
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	pr_info("econet_dmt_open: M35G_SPEC[%s] d1_lo=%u d1_mid=%u d1_hi=%u ds2=%u ds3=%u\n",
		tag, p_lo, p_mid, p_hi, p_ds2, p_ds3);
}

static void m35f_write_tx_tbl(u16 lin_gain, u8 bits);

static void m35g_run_phase(const char *tag, u8 bits, u16 lin_gain, u8 upshift, int secs_x2)
{
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int p, ev_n, i;

	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;

	iowrite8(upshift, g_hw.dmt_base + 0x0800U);
	iowrite32(0x000e39f5U, g_hw.dmt_base + 0x0888U);
	iowrite8(0U, g_hw.dmt_base + 0x0411U);
	m35f_write_tx_tbl(lin_gain, bits);
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	iowrite8(0U, g_hw.dmt_base + 0x0873U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);

	/* Sayaclari sifirla */
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;

	/* Yeni tablo sayfasini aktif et: R-P-COMB1 (state=21, cp=1, pg=1, ta=1) */
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
					       true, true, 0U, true);
	for (p = 0; p < secs_x2; p++) {
		u8 stf = ioread8(g_hw.dmt_base + 0x0507U);
		u16 dtf = ioread16(g_hw.dmt_base + 0x051aU);

		if (stf >= 5U && dtf >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
		}
		msleep(500);
		pr_info("econet_dmt_open: M35G[%s:%d] afe=%08x txf=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u) ev=%d\n",
			tag, p,
			ioread32(g_hw.dmt_base + 0x0808U),
			ioread32(g_hw.dmt_base + 0x0894U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU),
			ioread32(g_hw.dmt_base + 0x0c30U),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_hw.dmt_base ? g_irq_vdsl_w_neq4 : 0U,
			g_irq_vdsl_w_chg, atomic_read(&g_irq_vdsl_ev_cnt));
	}
	ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
	if (ev_n > (int)ECNT_VDSL_EV_CAP)
		ev_n = (int)ECNT_VDSL_EV_CAP;
	for (i = 0; i < ev_n && i < 16; i++)
		pr_info("econet_dmt_open: M35G_EV[%s:%02d] s=%u c20=%08x c24=%08x\n",
			tag, i, g_irq_vdsl_ev_idx[i], g_irq_vdsl_ev_c20[i], g_irq_vdsl_ev_c24[i]);
	m35g_fft_summary(tag);
}

static void m35g_run_vdsl2_disc(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35G_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35G_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* M34n chdly=0x01000003 kilidi */
	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35GLK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35G_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* P4_11 + DiagMode=0 + Showtime QAM/PRBS */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	(void)ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	m35g_fft_summary("PRE");

	/* IRQ-19 watch silahla (limit=120000 -> 30s) */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz 1: up=2, G8K, bits=0 (TX ~0x574f, R-P-COMB1 + SYNCHRO1 + R-MSG1) - 4.0s */
	m35g_run_phase("UP2_B0", 0U, 8192U, 2U, 8);
	/* Faz 2: up=2, G8K, bits=2 (4-QAM!) - 4.0s */
	m35g_run_phase("UP2_B2", 2U, 8192U, 2U, 8);

	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);
	pr_info("econet_dmt_open: M35G_DONE total_syms=%d irq=%d\n",
		atomic_read(&g_irq_vdsl_soc_count), atomic_read(&g_irq_count));
}

static void m35f_write_tx_tbl(u16 lin_gain, u8 bits)
{
	u16 exp_g = ecnt_vdsl2_qam_gain_to_exp(lin_gain);
	u32 i, n = 0U;

	for (i = 871U; i <= 1205U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_g << 16) | (((u32)bits & 0xfU) << 12) | (i & 0x0fffU),
			  g_hw.dmt_base + 0xc000U + n * 4U);
	for (i = 1972U; i <= 2782U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_g << 16) | (((u32)bits & 0xfU) << 12) | (i & 0x0fffU),
			  g_hw.dmt_base + 0xc000U + n * 4U);
	for (; n < 2520U; n++)
		iowrite32(0U, g_hw.dmt_base + 0xc000U + n * 4U);
}

static void m35f_probe_pwr(const char *tag, u16 lin_gain, u8 gain_exp,
			   u8 tx_upshift, u32 fltr_gain, u8 bits,
			   u8 st_type, bool toggle_pg, bool with_msg)
{
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	u32 afe0, afe1, tx_max, tx_tbl0;

	/* Once TX durdur -> AFE 0x0808 peak'ini gozlemlemek icin */
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_QUIET, 16U,
					       false, false, 0U, false);
	msleep(10);

	iowrite8(tx_upshift, g_hw.dmt_base + 0x0800U); /* HwAfeSetTxUpShiftFactor */
	iowrite32(fltr_gain, g_hw.dmt_base + 0x0888U); /* HwTxFltrSetGain */
	iowrite8(gain_exp, g_hw.dmt_base + 0x0411U);   /* HwQamSetTxGainExp */
	m35f_write_tx_tbl(lin_gain, bits);
	tx_tbl0 = ioread32(g_hw.dmt_base + 0xc000U);
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	iowrite8(0U, g_hw.dmt_base + 0x0873U);
	afe0 = ioread32(g_hw.dmt_base + 0x0808U);

	if (with_msg) {
		body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
							msg_body, sizeof(msg_body));
		memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
		hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
						       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
		if (hdlc_len > 0)
			hdlc_len += 4;
		(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 64U,
						       false, toggle_pg, 0U, false);
		(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
		(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 512U, 128U);
	} else {
		(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, st_type, 256U,
						       false, toggle_pg, 0U, false);
	}
	msleep(180);
	afe1 = ioread32(g_hw.dmt_base + 0x0808U);
	tx_max = ioread32(g_hw.dmt_base + 0x0894U);
	pr_info("econet_dmt_open: M35F_PWR[%s] g=%04x/%u up=%u fg=%08x b=%u st=%u pg=%d t0=%08x afe=%08x->%08x txfmax=%08x c20=%08x c24=%08x\n",
		tag, ecnt_vdsl2_qam_gain_to_exp(lin_gain), gain_exp, tx_upshift, fltr_gain,
		bits, st_type, toggle_pg ? 1 : 0, tx_tbl0, afe0, afe1, tx_max,
		ioread32(g_hw.dmt_base + 0x0c20U),
		ioread32(g_hw.dmt_base + 0x0c24U));
}

static void m35f_run_vdsl2_txpwr(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, p, ev_n, i;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	u32 afe_b_0800, afe_b_0880, afe_b_0888, afe_b_0894, afe_b_0898;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35F_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35F_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* M34n chdly=0x01000003 + PLL kilidi */
	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35FLK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35F_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* P4_11 + DiagMode=0 (SOC RX) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	iowrite32(0U, g_hw.dmt_base + 0x0c00U);
	iowrite32(0U, g_hw.dmt_base + 0x0c08U);

	(void)ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	afe_b_0800 = ioread32(g_hw.dmt_base + 0x0800U);
	afe_b_0880 = ioread32(g_hw.dmt_base + 0x0880U);
	afe_b_0888 = ioread32(g_hw.dmt_base + 0x0888U);
	afe_b_0894 = ioread32(g_hw.dmt_base + 0x0894U);
	afe_b_0898 = ioread32(g_hw.dmt_base + 0x0898U);
	pr_info("econet_dmt_open: M35F_REGS 0800=%08x 0880=%08x 0888=%08x 0894=%08x 0898=%08x 0410=%08x 0420=%08x 0518=%08x 051c=%08x 0520=%08x\n",
		afe_b_0800, afe_b_0880, afe_b_0888, afe_b_0894, afe_b_0898,
		ioread32(g_hw.dmt_base + 0x0410U),
		ioread32(g_hw.dmt_base + 0x0420U),
		ioread32(g_hw.dmt_base + 0x0518U),
		ioread32(g_hw.dmt_base + 0x051cU),
		ioread32(g_hw.dmt_base + 0x0520U));

	/* 1) Hangi parametre 0x0808 TX peak'i 0x16f4 -> 0x4000..0x6800 (stok R-P-COMB1/Showtime) seviyesine cikarir? */
	m35f_probe_pwr("G8K_UP0_PG0",  8192U,  0U, 0U, 0x000e39f5U, 0U, 21U, false, false);
	m35f_probe_pwr("G8K_UP0_PG1",  8192U,  0U, 0U, 0x000e39f5U, 0U, 21U, true,  false);
	m35f_probe_pwr("G16K_UP0_PG1", 16384U, 0U, 0U, 0x000e39f5U, 0U, 21U, true,  false);
	m35f_probe_pwr("G32K_UP0_PG1", 32768U, 0U, 0U, 0x000e39f5U, 0U, 21U, true,  false);
	m35f_probe_pwr("G8K_UP1_PG0",  8192U,  0U, 1U, 0x000e39f5U, 0U, 21U, false, false);
	m35f_probe_pwr("G8K_UP2_PG0",  8192U,  0U, 2U, 0x000e39f5U, 0U, 21U, false, false);
	m35f_probe_pwr("G8K_FG2X_PG0", 8192U,  0U, 0U, 0x001c73eaU, 0U, 21U, false, false);
	m35f_probe_pwr("G8K_FG4X_PG0", 8192U,  0U, 0U, 0x0038e7d4U, 0U, 21U, false, false);
	m35f_probe_pwr("G8K_MSG_UP1",  8192U,  0U, 1U, 0x000e39f5U, 0U, 15U, false, true);

	/* 2) G16K + UP1 (guvenli ~0x3000..0x6500 bandi) + 4.0s uzun R-P-COMB1/SYNCHRO1/R-MSG1 + IRQ-19 izleme */
	iowrite8(1U, g_hw.dmt_base + 0x0800U);
	iowrite32(0x000e39f5U, g_hw.dmt_base + 0x0888U);
	iowrite8(0U, g_hw.dmt_base + 0x0411U);
	m35f_write_tx_tbl(16384U, 0U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);

	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;

	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Ilk Comb1 (pg=1 ile yeni tablo aktif!) */
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
					       false, true, 0U, false);
	for (p = 0; p < 8; p++) {
		u8 stf = ioread8(g_hw.dmt_base + 0x0507U);
		u16 dtf = ioread16(g_hw.dmt_base + 0x051aU);

		if (stf >= 5U && dtf >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
		}
		msleep(500);
		pr_info("econet_dmt_open: M35F_T[%d] s=%d stf=%u dtf=%u afe=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u) ev=%d\n",
			p, atomic_read(&g_irq_vdsl_soc_count),
			ioread8(g_hw.dmt_base + 0x0507U),
			ioread16(g_hw.dmt_base + 0x051aU),
			ioread32(g_hw.dmt_base + 0x0808U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU),
			ioread32(g_hw.dmt_base + 0x0c30U),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
			atomic_read(&g_irq_vdsl_ev_cnt));
	}

	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);

	ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
	if (ev_n > (int)ECNT_VDSL_EV_CAP)
		ev_n = (int)ECNT_VDSL_EV_CAP;
	pr_info("econet_dmt_open: M35F_EV_TOTAL=%d logged=%d\n", atomic_read(&g_irq_vdsl_ev_cnt), ev_n);
	for (i = 0; i < ev_n && i < 24; i++)
		pr_info("econet_dmt_open: M35F_EV[%02d] s=%u c20=%08x c24=%08x\n",
			i, g_irq_vdsl_ev_idx[i], g_irq_vdsl_ev_c20[i], g_irq_vdsl_ev_c24[i]);
}

static void m35e_tx_cfg_probe(const char *tag, u16 lin_gain, u8 gain_exp, u8 bits,
			      u8 st_type, u16 syms, bool cp, bool pg, bool ta,
			      bool with_msg)
{
	u16 exp_g = ecnt_vdsl2_qam_gain_to_exp(lin_gain);
	u32 i, n = 0U, afe0, afe1, d1_101, d1_250, d1_500;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int rc;

	/* TX QAM tablosunu (DMT+0xc000) yeni gain/bits ile doldur */
	iowrite8(gain_exp, g_hw.dmt_base + 0x0411U);
	for (i = 871U; i <= 1205U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_g << 16) | (((u32)bits & 0xfU) << 12) | (i & 0x0fffU),
			  g_hw.dmt_base + 0xc000U + n * 4U);
	for (i = 1972U; i <= 2782U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_g << 16) | (((u32)bits & 0xfU) << 12) | (i & 0x0fffU),
			  g_hw.dmt_base + 0xc000U + n * 4U);
	for (; n < 2520U; n++)
		iowrite32(0U, g_hw.dmt_base + 0xc000U + n * 4U);

	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	iowrite8(0U, g_hw.dmt_base + 0x0873U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	afe0 = ioread32(g_hw.dmt_base + 0x0808U);

	if (with_msg) {
		body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
							msg_body, sizeof(msg_body));
		memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
		hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
						       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
		if (hdlc_len > 0)
			hdlc_len += 4;
		(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, cp);
		rc = ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, syms, 256U);
	} else {
		rc = ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, st_type, syms, cp, pg, 0U, ta);
	}
	msleep(160);
	afe1 = ioread32(g_hw.dmt_base + 0x0808U);

	/* DS1 guc degisti mi? (DiagMode=3) */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U);
	msleep(15);
	d1_101 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 101U - 32U);
	d1_250 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 250U - 32U);
	d1_500 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 500U - 32U);

	/* P4_11 SOC tekrar oku */
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	msleep(15);
	pr_info("econet_dmt_open: M35E_TX[%s] rc=%d g=%04x/%u b=%u st=%u/%u/%d%d%d afe=%08x->%08x stf=%u dtf=%u d3=(%06x,%06x,%06x) c20=%08x c24=%08x\n",
		tag, rc, exp_g, gain_exp, bits, st_type, syms, cp ? 1 : 0, pg ? 1 : 0, ta ? 1 : 0,
		afe0, afe1,
		ioread8(g_hw.dmt_base + 0x0507U),
		ioread16(g_hw.dmt_base + 0x051aU),
		d1_101, d1_250, d1_500,
		ioread32(g_hw.dmt_base + 0x0c20U),
		ioread32(g_hw.dmt_base + 0x0c24U));
}

static void m35e_run_vdsl2_matrix(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, ci;
	u16 i;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35E_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35E_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* 12 deneme ile chdly=0x01000003 kilitle */
	for (tr = 0; tr < 12; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35ELK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35E_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* A) TrnPatGen matrisi (0..10) x op=(0/1, 1/1) - TX kapaliyken! */
	{
		static const struct { const char *t; u8 p, o7, o3; } tbl[] = {
			{ "P0_01",  0U, 0U, 1U }, { "P0_11",  0U, 1U, 1U },
			{ "P3_01",  3U, 0U, 1U }, { "P3_11",  3U, 1U, 1U },
			{ "P4_01",  4U, 0U, 1U }, { "P4_11",  4U, 1U, 1U },
			{ "P8_01",  8U, 0U, 1U }, { "P8_11",  8U, 1U, 1U },
			{ "P9_01",  9U, 0U, 1U }, { "P10_01", 10U, 0U, 1U },
			{ "P10_11", 10U, 1U, 1U },
		};
		iowrite8(0U, g_hw.dmt_base + 0x0c38U);
		iowrite8(0U, g_hw.dmt_base + 0x0c39U);
		for (ci = 0; ci < (int)ARRAY_SIZE(tbl); ci++)
			(void)m34j_probe(tbl[ci].t, tbl[ci].p, tbl[ci].o7, tbl[ci].o3);
	}

	/* B) P4_11 + Showtime QAM/PRBS hazirla + TX matrisi (bits=0 vs 2, gain=8192 vs 16384 vs 32768, st=21 vs 15 vs 31 vs 20/19/20) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	(void)ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);

	/* M35e: HwAfeGetMaxValue (0x0808) gercekten sifirlaniyor mu diye once test et */
	m35e_tx_cfg_probe("ST21_G8K_B0",  8192U, 0U, 0U, 21U, 512U, false, false, false, false);
	m35e_tx_cfg_probe("ST21_G8K_B2",  8192U, 0U, 2U, 21U, 512U, false, false, false, false);
	m35e_tx_cfg_probe("ST21_PG1",     8192U, 0U, 2U, 21U, 512U, true,  true,  true,  false);
	m35e_tx_cfg_probe("ST31_EXIT",    8192U, 0U, 0U, 31U, 256U, true,  true,  true,  false);
	m35e_tx_cfg_probe("ST15_MSG_B0",  8192U, 0U, 0U, 15U, 512U, false, false, false, true);
	m35e_tx_cfg_probe("ST15_MSG_B2",  8192U, 0U, 2U, 15U, 512U, false, false, false, true);
	m35e_tx_cfg_probe("ST21_G16K_B2", 16384U, 0U, 2U, 21U, 512U, false, false, false, false);
	m35e_tx_cfg_probe("ST21_G16K_E1", 16384U, 1U, 2U, 21U, 512U, false, false, false, false);

	/* C) DS1 100..400 DiagMode=3 kontrol (TX sonrasi DSLAM faz degistirdi mi?) */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(3U, g_hw.dmt_base + 0x0c39U);
	msleep(30);
	pr_info("econet_dmt_open: M35E_POST_D3 t101=%06x t128=%06x t173=%06x t250=%06x t400=%06x t500=%06x\n",
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 101U - 32U),
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 128U - 32U),
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 173U - 32U),
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 250U - 32U),
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 400U - 32U),
		ecnt_vdsl_hw_read_diag_ram(&g_hw, 500U - 32U));
	(void)i;
}

static void m35d_test_pilot(const char *tag, u16 pilot)
{
	u32 ac4_0, acc_0, ac4_1, acc_1, c20_0, c20_1, c24_1;
	int i, eq4 = 0, chg = 0;
	u32 prev = 0U, w0 = 0U, w1 = 0U;
	int last_s = -1, spin = 0;

	iowrite8(0U, g_hw.dmt_base + 0x0a29U);
	iowrite16(pilot, g_hw.dmt_base + 0x0a2eU);
	iowrite8(1U, g_hw.dmt_base + 0x0a33U);
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0ac2U);
	iowrite8(1U, g_hw.dmt_base + 0x0ac3U);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	msleep(100);
	ac4_0 = ioread32(g_hw.dmt_base + 0x0ac4U);
	acc_0 = ioread32(g_hw.dmt_base + 0x0accU);
	c20_0 = ioread32(g_hw.dmt_base + 0x0c20U);

	for (i = 0; i < 200 && spin < 8000; spin++) {
		int cs = (int)(ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) & ECNT_DMT_DIAG_SYM_MASK);

		if (cs != last_s) {
			u32 cw = ioread32(g_hw.dmt_base + 0x0c20U);
			u8 b0 = (u8)(cw & 0xffU);
			u8 b1 = (u8)((cw >> 8) & 0xffU);
			u8 b2 = (u8)((cw >> 16) & 0xffU);
			u8 b3 = (u8)((cw >> 24) & 0xffU);

			if (i == 0)
				w0 = cw;
			else if (cw != prev)
				chg++;
			w1 = cw;
			prev = cw;
			if (b0 == b1 && b1 == b2 && b2 == b3)
				eq4++;
			last_s = cs;
			i++;
		} else {
			udelay(20);
		}
	}
	ac4_1 = ioread32(g_hw.dmt_base + 0x0ac4U);
	acc_1 = ioread32(g_hw.dmt_base + 0x0accU);
	c20_1 = ioread32(g_hw.dmt_base + 0x0c20U);
	c24_1 = ioread32(g_hw.dmt_base + 0x0c24U);
	pr_info("econet_dmt_open: M35D_PILOT[%s] p=%u n=%d eq4=%d chg=%d ac4=%08x->%08x acc=%08x->%08x c20=%08x/%08x/%08x c24=%08x\n",
		tag, pilot, i, eq4, chg, ac4_0, ac4_1, acc_0, acc_1, c20_0, w0, w1, c24_1);
	(void)c20_1;
}

static void m35d_run_vdsl2_scan(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr;
	u16 g, t;
	u32 best_tone[5] = { 0 };
	u32 best_pwr[5] = { 0 };

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35D_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35D_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* 1) FEQ KAPALI (op=0/0, DiagMode=4): DS1 10-tonluk gruplarda GERCEK FFT guc profili! */
	iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(0U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(4U, g_hw.dmt_base + 0x0c39U);
	msleep(60);

	for (g = 32; g < 850; g += 10) {
		u32 mx = 0U, active = 0U;
		u16 mt = g;

		for (t = g; t < g + 10U && t <= 859U; t++) {
			u32 v = ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 32U));
			u32 pwr = v; /* DiagMode=4 FFT guc kelimesi (unsigned) */

			/* bazi modlarda Re,Im signed paketli gelir; 2 olcegi de gosterelim */
			if (pwr > mx) {
				mx = pwr;
				mt = t;
			}
			if (pwr > 0x10000U)
				active++;
		}
		if ((g >= 32U && g <= 222U) || (g >= 472U && g <= 532U) || (g >= 292U && g <= 372U) || active >= 8U) {
			pr_info("econet_dmt_open: M35D_G[%03u..%03u] act=%u max=%08x@%u\n",
				g, g + 9U, active, mx, mt);
		}
	}

	/* DS1 tek tek tonlar: 98..165 arasinda hangi tonlar dolu? (101..157 vs digerleri!) */
	{
		int r;

		for (r = 0; r < 6; r++) {
			u16 base = (u16)(98 + r * 12);
			u32 d[12];
			int k;

			for (k = 0; k < 12; k++)
				d[k] = ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(base + k - 32U));
			pr_info("econet_dmt_open: M35D_T[%03u..%03u] %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
				base, base + 11U,
				d[0], d[1], d[2], d[3], d[4], d[5],
				d[6], d[7], d[8], d[9], d[10], d[11]);
		}
	}

	/* DS1/DS2/DS3 en guclu 5 tek tonu (Re^2+Im^2 yerine unsigned max ve DiagMode=4 ilk 8) */
	for (t = 32; t <= 859; t++) {
		u32 v = ecnt_vdsl_hw_read_diag_ram(&g_hw, (u16)(t - 32U));
		u32 pwr = ecnt_vdsl2_iq_pwr(v);
		int k, m;

		for (k = 0; k < 5; k++) {
			if (pwr > best_pwr[k]) {
				for (m = 4; m > k; m--) {
					best_pwr[m] = best_pwr[m - 1];
					best_tone[m] = best_tone[m - 1];
				}
				best_pwr[k] = pwr;
				best_tone[k] = t;
				break;
			}
		}
	}
	pr_info("econet_dmt_open: M35D_TOP5 %u(%u) %u(%u) %u(%u) %u(%u) %u(%u)\n",
		best_tone[0], best_pwr[0], best_tone[1], best_pwr[1],
		best_tone[2], best_pwr[2], best_tone[3], best_pwr[3],
		best_tone[4], best_pwr[4]);

	/* 2) DiagMode=0..6 c20/c24 ve c3c[101] taramasi (0x0c3c formatini netlestir) */
	{
		int dm;

		for (dm = 0; dm <= 6; dm++) {
			u32 s101, s102, s128, s490, s502;

			iowrite8((u8)dm, g_hw.dmt_base + 0x0c39U);
			msleep(15);
			s101 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 101U - 32U);
			s102 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 102U - 32U);
			s128 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 128U - 32U);
			s490 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 490U - 32U);
			s502 = ecnt_vdsl_hw_read_diag_ram(&g_hw, 502U - 32U);
			pr_info("econet_dmt_open: M35D_DM[%d] t101=%08x t102=%08x t128=%08x t490=%08x t502=%08x c20=%08x c24=%08x\n",
				dm, s101, s102, s128, s490, s502,
				ioread32(g_hw.dmt_base + 0x0c20U),
				ioread32(g_hw.dmt_base + 0x0c24U));
		}
	}

	/* 3) M34n TEQ/FEQ kilidi + PRBS=0x0500/11 + QAM=0x157e yazinca c24 degisiyor mu? */
	for (tr = 0; tr < 4; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35DLK", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35D_LOCK tr=%d fsm=%u chdly=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx, eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* 4) Pilot1 karsilastirmasi: 128 vs 490 vs 502 vs 101 vs 157 vs 256 vs 301 vs 351 */
	m35d_test_pilot("P128", 128U);
	m35d_test_pilot("P101", 101U);
	m35d_test_pilot("P157", 157U);
	m35d_test_pilot("P256", 256U);
	m35d_test_pilot("P301", 301U);
	m35d_test_pilot("P490", 490U);
	m35d_test_pilot("P502", 502U);
	m35d_test_pilot("P128B", 128U);

	/* 5) TX KAPALIYKEN sadece Showtime QAM+PRBS yazinca c24=0x0f oluyor mu? */
	ecnt_vdsl_hw_write_qam_cfg(&g_hw, 0x0000U, 0x157eU);
	iowrite32(0x00000500U, g_hw.dmt_base + 0x051cU);
	iowrite32(0x0000000bU, g_hw.dmt_base + 0x0520U);
	msleep(50);
	pr_info("econet_dmt_open: M35D_POST_PRBS c20=%08x c24=%08x ac4=%08x acc=%08x\n",
		ioread32(g_hw.dmt_base + 0x0c20U),
		ioread32(g_hw.dmt_base + 0x0c24U),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0accU));
}

static void m35c_run_vdsl2_tx(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, p, ev_n, i;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	u32 pk_e0 = 0U, pk_e1 = 0U, pk_e0_pg = 0U;
	u8 best_exp = 0U;
	bool best_pg = false;
	u32 soc_tones_pwr[16];
	static const u16 soc_seq[16] = {
		69, 71, 73, 75, 79, 81, 83, 85,
		99, 101, 103, 105, 119, 121, 123, 125
	};

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35C_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35C_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* M34n kanitlanmis chdly=0x01000003 + PLL kilidi */
	for (tr = 0; tr < 8; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35CTRY", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35C_LOCK tr=%d fsm=%u chdly=%08x ac4=%08x acc=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx,
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU), eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* P4_11 + DiagMode=0 (SOC RX) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	iowrite32(0U, g_hw.dmt_base + 0x0c00U);
	iowrite32(0U, g_hw.dmt_base + 0x0c08U);

	/* Watch mode (limit=120000 -> 30s) silahla */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;

	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* 0.5 s RX baseline */
	msleep(500);
	pr_info("econet_dmt_open: M35C_BASE s=%d afe=%08x ac4=%08x acc=%08x c30=%08x q08=%08x q10=%08x q20=%08x p1c=%08x p20=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u)\n",
		atomic_read(&g_irq_vdsl_soc_count),
		ioread32(g_hw.dmt_base + 0x0808U),
		ioread32(g_hw.dmt_base + 0x0ac4U),
		ioread32(g_hw.dmt_base + 0x0accU),
		ioread32(g_hw.dmt_base + 0x0c30U),
		ioread32(g_hw.dmt_base + 0x0408U),
		ioread32(g_hw.dmt_base + 0x0410U),
		ioread32(g_hw.dmt_base + 0x0420U),
		ioread32(g_hw.dmt_base + 0x051cU),
		ioread32(g_hw.dmt_base + 0x0520U),
		g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
		g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg);

	/* M35c TX init: PRBS(0x0500, 11) + QAM Showtime + exp probe (0 vs 1 vs tbl_page) */
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;

	/* Probe A: exp=0, pg=0 */
	rc = ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 256U,
					       false, false, 0U, false);
	msleep(40);
	pk_e0 = ioread32(g_hw.dmt_base + 0x0808U) >> 16;

	/* Probe B: exp=1, pg=0 */
	iowrite8(1U, g_hw.dmt_base + 0x0411U);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 256U,
					       false, false, 0U, false);
	msleep(40);
	pk_e1 = ioread32(g_hw.dmt_base + 0x0808U) >> 16;

	/* Probe C: exp=0 + stok Vdsl2RQuiet1 cikisi (cp=1, tbl_page=1, ta=1) */
	iowrite8(0U, g_hw.dmt_base + 0x0411U);
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
					       true, true, 0U, true);
	msleep(40);
	pk_e0_pg = ioread32(g_hw.dmt_base + 0x0808U) >> 16;

	best_exp = 0U;
	best_pg = (pk_e0_pg > pk_e0);
	if (pk_e1 > pk_e0 && pk_e1 > pk_e0_pg) {
		best_exp = 1U;
		best_pg = false;
	}
	iowrite8(best_exp, g_hw.dmt_base + 0x0411U);
	pr_info("econet_dmt_open: M35C_TX_PROBE rc=%d q08=%08x q10=%08x q20=%08x p1c=%08x p20=%08x pk=(e0:%04x e1:%04x e0pg:%04x) pick=(exp=%u,pg=%d)\n",
		rc,
		ioread32(g_hw.dmt_base + 0x0408U),
		ioread32(g_hw.dmt_base + 0x0410U),
		ioread32(g_hw.dmt_base + 0x0420U),
		ioread32(g_hw.dmt_base + 0x051cU),
		ioread32(g_hw.dmt_base + 0x0520U),
		pk_e0, pk_e1, pk_e0_pg, best_exp, best_pg ? 1 : 0);

	/* 5.0 s (10 x 500 ms) aktif R-P-COMB1 + SYNCHRO1 + R-MSG1 yayini + IRQ-19 izleme */
	for (p = 0; p < 10; p++) {
		u8 stf = ioread8(g_hw.dmt_base + 0x0507U);
		u16 dtf = ioread16(g_hw.dmt_base + 0x051aU);

		if (stf >= 5U && dtf >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
		}
		msleep(500);
		pr_info("econet_dmt_open: M35C_T[%d] s=%d stf=%u dtf=%u afe=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u) ev=%d\n",
			p, atomic_read(&g_irq_vdsl_soc_count),
			ioread8(g_hw.dmt_base + 0x0507U),
			ioread16(g_hw.dmt_base + 0x051aU),
			ioread32(g_hw.dmt_base + 0x0808U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU),
			ioread32(g_hw.dmt_base + 0x0c30U),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
			atomic_read(&g_irq_vdsl_ev_cnt));
	}

	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);

	ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
	if (ev_n > (int)ECNT_VDSL_EV_CAP)
		ev_n = (int)ECNT_VDSL_EV_CAP;
	pr_info("econet_dmt_open: M35C_EV_TOTAL=%d logged=%d total_syms=%d irq=%d\n",
		atomic_read(&g_irq_vdsl_ev_cnt), ev_n,
		atomic_read(&g_irq_vdsl_soc_count), atomic_read(&g_irq_count));
	for (i = 0; i < ev_n && i < 48; i++) {
		pr_info("econet_dmt_open: M35C_EV[%02d] s=%u sym=%03u c20=%08x c24=%08x\n",
			i, g_irq_vdsl_ev_idx[i], g_irq_vdsl_ev_sym[i],
			g_irq_vdsl_ev_c20[i], g_irq_vdsl_ev_c24[i]);
	}

	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(4U, g_hw.dmt_base + 0x0c39U);
	msleep(100);
	m35b_log_band_fft("DS1", 0U, 827U);
	m35b_log_band_fft("DS2", 828U, 1573U);
	m35b_log_band_fft("DS3", 1574U, 2740U);
	for (i = 0; i < 16; i++)
		soc_tones_pwr[i] = ecnt_vdsl_hw_read_diag_ram(&g_hw, soc_seq[i]);
	pr_info("econet_dmt_open: M35C_SOC16 %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
		soc_tones_pwr[0], soc_tones_pwr[1], soc_tones_pwr[2], soc_tones_pwr[3],
		soc_tones_pwr[4], soc_tones_pwr[5], soc_tones_pwr[6], soc_tones_pwr[7],
		soc_tones_pwr[8], soc_tones_pwr[9], soc_tones_pwr[10], soc_tones_pwr[11],
		soc_tones_pwr[12], soc_tones_pwr[13], soc_tones_pwr[14], soc_tones_pwr[15]);
}

static void m35b_log_band_fft(const char *tag, u16 s0, u16 s1)
{
	u16 seq;
	u32 mx = 0U, nz = 0U, sum_hi = 0U;
	u16 mx_seq = s0;

	for (seq = s0; seq <= s1; seq++) {
		u32 v = ecnt_vdsl_hw_read_diag_ram(&g_hw, seq);

		if (v > 0U)
			nz++;
		if (v > mx) {
			mx = v;
			mx_seq = seq;
		}
		sum_hi += (v >> 8);
	}
	pr_info("econet_dmt_open: M35B_FFT[%s] s=%u..%u nz=%u max=%08x@%u sum_hi=%u\n",
		tag, s0, s1, nz, mx, mx_seq, sum_hi);
}

static void m35b_run_vdsl2_tx(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, p, ev_n, i;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	u32 tx_peak_p0 = 0U, tx_peak_p1 = 0U;
	bool use_pg = false;
	u32 soc_tones_pwr[16];
	u16 soc_seq[16] = {
		69, 71, 73, 75, 79, 81, 83, 85,
		99, 101, 103, 105, 119, 121, 123, 125
	}; /* DS1 baslangic=32 => tone 101..157 -> seq=69..125 */

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35B_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35B_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* M34n kanitlanmis chdly=0x01000003 + PLL kilidi */
	for (tr = 0; tr < 8; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35BTRY", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35B_LOCK tr=%d fsm=%u chdly=%08x ac4=%08x acc=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx,
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU), eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* P4_11 + DiagMode=0 (SOC RX) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	iowrite32(0U, g_hw.dmt_base + 0x0c00U);
	iowrite32(0U, g_hw.dmt_base + 0x0c08U);

	/* Uzun sureli non-idle / neq4 izlemeyi silahla */
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	atomic_set(&g_irq_vdsl_ev_cnt, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_vdsl_w_7e = 0U;
	g_irq_vdsl_w_81 = 0U;
	g_irq_vdsl_w_q90 = 0U;
	g_irq_vdsl_w_oth = 0U;
	g_irq_vdsl_w_neq4 = 0U;
	g_irq_vdsl_w_chg = 0U;
	g_irq_vdsl_w_prev = 0U;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = true;
	g_irq_vdsl_soc_armed = true;

	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	/* Faz A: 2.5 s saf R-P-QUIET1 (TX KAPALI) - O-SIGNATURE bekliyor mu? */
	for (p = 0; p < 5; p++) {
		msleep(500);
		pr_info("econet_dmt_open: M35B_PA[%d] s=%d afe=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u) ev=%d\n",
			p, atomic_read(&g_irq_vdsl_soc_count),
			ioread32(g_hw.dmt_base + 0x0808U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU),
			ioread32(g_hw.dmt_base + 0x0c30U),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
			atomic_read(&g_irq_vdsl_ev_cnt));
	}

	/* Faz B: TX ACIK (gain=8192->0x0b00, gain_exp=1 -> +6 dB, stok Vdsl2HwTxReset!) */
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;

	rc = ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 1U);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);

	/* Once toggle_tbl_page=0 (bit 24=0) ile TX peak olc */
	(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 256U,
					       false, false, 0U, false);
	msleep(30);
	tx_peak_p0 = ioread32(g_hw.dmt_base + 0x0808U) >> 16;
	if (tx_peak_p0 < 0x0500U) {
		use_pg = true;
		(void)ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 256U,
						       false, true, 0U, false);
		msleep(30);
		tx_peak_p1 = ioread32(g_hw.dmt_base + 0x0808U) >> 16;
	}
	pr_info("econet_dmt_open: M35B_TX_PG rc=%d exp=1 p0_pk=%04x p1_pk=%04x use_pg=%d\n",
		rc, tx_peak_p0, tx_peak_p1, use_pg ? 1 : 0);

	/* 3.0 s boyunca tekrarli R-P-SYNCHRO1 + R-MSG1 (0x81) gonder ve her 500 ms raporla */
	for (p = 0; p < 6; p++) {
		u8 stf = ioread8(g_hw.dmt_base + 0x0507U);
		u16 dtf = ioread16(g_hw.dmt_base + 0x051aU);

		if (stf >= 5U && dtf >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
		}
		msleep(500);
		pr_info("econet_dmt_open: M35B_PB[%d] s=%d stf=%u dtf=%u afe=%08x ac4=%08x acc=%08x c30=%08x c20=%08x c24=%08x h=(7e:%u 81:%u q90:%u oth:%u neq4:%u chg:%u) ev=%d\n",
			p, atomic_read(&g_irq_vdsl_soc_count),
			ioread8(g_hw.dmt_base + 0x0507U),
			ioread16(g_hw.dmt_base + 0x051aU),
			ioread32(g_hw.dmt_base + 0x0808U),
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU),
			ioread32(g_hw.dmt_base + 0x0c30U),
			ioread32(g_hw.dmt_base + 0x0c20U),
			ioread32(g_hw.dmt_base + 0x0c24U),
			g_irq_vdsl_w_7e, g_irq_vdsl_w_81, g_irq_vdsl_w_q90,
			g_irq_vdsl_w_oth, g_irq_vdsl_w_neq4, g_irq_vdsl_w_chg,
			atomic_read(&g_irq_vdsl_ev_cnt));
	}

	/* IRQ yakalamayi durdur */
	ecnt_dmt_kick_set(false);
	g_irq_vdsl_soc_armed = false;
	g_irq_vdsl_watch_mode = false;
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_irq_disable_once(g_irq_num);

	/* Yakalanan non-idle / non-90deg / neq4 olaylarini bas */
	ev_n = atomic_read(&g_irq_vdsl_ev_cnt);
	if (ev_n > (int)ECNT_VDSL_EV_CAP)
		ev_n = (int)ECNT_VDSL_EV_CAP;
	pr_info("econet_dmt_open: M35B_EV_TOTAL=%d logged=%d total_syms=%d irq=%d\n",
		atomic_read(&g_irq_vdsl_ev_cnt), ev_n,
		atomic_read(&g_irq_vdsl_soc_count), atomic_read(&g_irq_count));
	for (i = 0; i < ev_n && i < 48; i++) {
		pr_info("econet_dmt_open: M35B_EV[%02d] s=%u sym=%03u c20=%08x c24=%08x\n",
			i, g_irq_vdsl_ev_idx[i], g_irq_vdsl_ev_sym[i],
			g_irq_vdsl_ev_c20[i], g_irq_vdsl_ev_c24[i]);
	}

	/* Faz C: DiagMode=4 FFT spektrum kontrolu (DS1/DS2/DS3 + 16 SOC tonu) */
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(4U, g_hw.dmt_base + 0x0c39U);
	msleep(100);
	m35b_log_band_fft("DS1", 0U, 827U);
	m35b_log_band_fft("DS2", 828U, 1573U);
	m35b_log_band_fft("DS3", 1574U, 2740U);
	for (i = 0; i < 16; i++)
		soc_tones_pwr[i] = ecnt_vdsl_hw_read_diag_ram(&g_hw, soc_seq[i]);
	pr_info("econet_dmt_open: M35B_SOC16 %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
		soc_tones_pwr[0], soc_tones_pwr[1], soc_tones_pwr[2], soc_tones_pwr[3],
		soc_tones_pwr[4], soc_tones_pwr[5], soc_tones_pwr[6], soc_tones_pwr[7],
		soc_tones_pwr[8], soc_tones_pwr[9], soc_tones_pwr[10], soc_tones_pwr[11],
		soc_tones_pwr[12], soc_tones_pwr[13], soc_tones_pwr[14], soc_tones_pwr[15]);
}

static void m35_run_vdsl2_tx(void)
{
	u8 p10_diff = 0U, chdly_fsm = 0xffU;
	u32 p5d_ok = 0U, p5d_err = 0U, chdly_idx = 0U;
	int rc, it, tr, w, s, cap_n, i, j;
	u8 msg_body[32], hdlc_buf[96];
	size_t body_len, hdlc_len;
	int rc_init, rc_comb, rc_syn, rc_soc;
	u32 top_w[8] = { 0 };
	u32 top_c[8] = { 0 };
	int top_n = 0;
	struct ecnt_vdsl2_soc_rx *rx = NULL;
	u32 afe_pre, afe_mid, afe_post;
	u8 stf_pre, stf_post;
	u16 dtf_pre, dtf_post;
	u32 acc_pre, acc_post, ac4_pre, ac4_post;
	u32 c30_pre, c30_post;
	u32 tx_tbl0, tx_tbl335;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M35_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M35_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;

	/* DSLAM enerjisi yukselene kadar bekle */
	for (it = 0; it < 65; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808U);
		if (it >= 10 && (afe & 0xffffU) > 0x2b00U)
			break;
	}

	/* M34n kanitlanmis chdly=0x01000003 + PLL kilidi */
	for (tr = 0; tr < 8; tr++) {
		int eq_chk;

		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
		msleep(5);
		ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
		ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
		iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
		iowrite8(1U, g_hw.dmt_base + 0x0a33U);
		iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
		iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
		msleep(8);
		iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
		ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
		ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
		msleep(40);
		eq_chk = m34j_probe("M35TRY", 4U, 1U, 1U);
		pr_info("econet_dmt_open: M35_LOCK tr=%d fsm=%u chdly=%08x ac4=%08x acc=%08x eq4=%d\n",
			tr, chdly_fsm, chdly_idx,
			ioread32(g_hw.dmt_base + 0x0ac4U),
			ioread32(g_hw.dmt_base + 0x0accU), eq_chk);
		if (eq_chk >= 48)
			break;
	}

	/* P4_11 + DiagMode=0 (SOC RX acik) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0bU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0fU);
	iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
	iowrite8(0U, g_hw.dmt_base + 0x0c38U);
	iowrite8(0U, g_hw.dmt_base + 0x0c39U);
	iowrite32(0U, g_hw.dmt_base + 0x0c00U);
	iowrite32(0U, g_hw.dmt_base + 0x0c08U);

	/* M35: R-MSG1 + HDLC cercevesi hazirla */
	body_len = ecnt_vdsl2_build_r_msg1_body(0x0000U, 495U, 0xe0U, 320U,
						msg_body, sizeof(msg_body));
	/* Basina 4 adet 0x7e flag ekleyerek HDLC yakalamayi kolaylastir */
	memset(hdlc_buf, VDSL2_SOC_FLAG_OCTET, 4);
	hdlc_len = ecnt_vdsl2_soc_hdlc_encode(msg_body, body_len,
					       hdlc_buf + 4, sizeof(hdlc_buf) - 4);
	if (hdlc_len > 0)
		hdlc_len += 4;

	/* IRQ-19 yakalamayi TX baslamadan hemen once silahla */
	rx = kzalloc(sizeof(*rx), GFP_KERNEL);
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_first_sym, -1);
	atomic_set(&g_irq_last_sym, -1);
	atomic_set(&g_irq_vdsl_soc_count, 0);
	g_irq_vdsl_soc_last_sym = -1;
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_use_stock_ack = true;
	g_irq_vdsl_watch_mode = false;
	g_irq_vdsl_soc_armed = true;

	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	afe_pre = ioread32(g_hw.dmt_base + 0x0808U);
	ac4_pre = ioread32(g_hw.dmt_base + 0x0ac4U);
	acc_pre = ioread32(g_hw.dmt_base + 0x0accU);
	c30_pre = ioread32(g_hw.dmt_base + 0x0c30U);

	/* TX donanimini kur (DMT+0xc000 1146 ton, gain=8192->0x0b00, exp=0, 0x0873=0) */
	rc_init = ecnt_vdsl_hw_init_tx_cd1_17a(&g_hw, 8192U, 0U);
	tx_tbl0 = ioread32(g_hw.dmt_base + 0xc000U);
	tx_tbl335 = ioread32(g_hw.dmt_base + 0xc000U + 335U * 4U);

	/* SymGen FIFO temizle ve Discovery 1 dizisini kuyruga bas:
	 *   1) R-P-CD1 / Comb1: Signal(21, 512, 1, 1, 0, 1)  (~128 ms)
	 *   2) R-P-SYNCHRO1:    (20,5,0) -> (19,5,0) -> (20,5,0) (15 sembol)
	 *   3) R-MSG1 (0x81):   4x 0x7e + HDLC(R-MSG1) -> Signal(15, 1023) + Signal(21, 512)
	 */
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	stf_pre = ioread8(g_hw.dmt_base + 0x0507U);
	dtf_pre = ioread16(g_hw.dmt_base + 0x051aU);

	rc_comb = ecnt_vdsl_hw_symgen_vdsl2_signal(&g_hw, VDSL2_SYMGEN_ST_CD1_IDLE, 512U,
						   true, true, 0U, true);
	rc_syn = ecnt_vdsl_hw_symgen_vdsl2_synchro(&g_hw, false);
	rc_soc = ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
	stf_post = ioread8(g_hw.dmt_base + 0x0507U);
	dtf_post = ioread16(g_hw.dmt_base + 0x051aU);

	msleep(180);
	afe_mid = ioread32(g_hw.dmt_base + 0x0808U);
	pr_info("econet_dmt_open: M35_TX_START rc=(%d,%d,%d,%d) hlen=%zu tbl=(%08x,%08x) stf=%u->%u dtf=%u->%u dac=%u mid_stf=%u mid_dtf=%u\n",
		rc_init, rc_comb, rc_syn, rc_soc, hdlc_len, tx_tbl0, tx_tbl335,
		stf_pre, stf_post, dtf_pre, dtf_post,
		ioread8(g_hw.dmt_base + 0x0873U),
		ioread8(g_hw.dmt_base + 0x0507U),
		ioread16(g_hw.dmt_base + 0x051aU));

	/* 4096 sembol (~1.024 s) tamamlanana kadar bekle + ek TX R-MSG1 yenile */
	for (w = 0; w < 140; w++) {
		msleep(10);
		if (w == 45 && ioread8(g_hw.dmt_base + 0x0507U) >= 2U &&
		    ioread16(g_hw.dmt_base + 0x051aU) >= hdlc_len + 4U) {
			(void)ecnt_vdsl_hw_tx_soc_frame(&g_hw, hdlc_buf, (u16)hdlc_len, 1023U, 512U);
		}
		if (!g_irq_vdsl_soc_armed)
			break;
	}
	ecnt_dmt_kick_set(false);
	if (g_irq_vdsl_soc_armed) {
		g_irq_vdsl_soc_armed = false;
		ecnt_hal_set_int_mask_all(&g_hw, false);
		ecnt_irq_disable_once(g_irq_num);
	}

	afe_post = ioread32(g_hw.dmt_base + 0x0808U);
	ac4_post = ioread32(g_hw.dmt_base + 0x0ac4U);
	acc_post = ioread32(g_hw.dmt_base + 0x0accU);
	c30_post = ioread32(g_hw.dmt_base + 0x0c30U);
	pr_info("econet_dmt_open: M35_HW_DIFF afe=%08x->%08x->%08x ac4=%08x->%08x acc=%08x->%08x c30=%08x->%08x end_stf=%u end_dtf=%u txfltr=%08x\n",
		afe_pre, afe_mid, afe_post, ac4_pre, ac4_post, acc_pre, acc_post, c30_pre, c30_post,
		ioread8(g_hw.dmt_base + 0x0507U),
		ioread16(g_hw.dmt_base + 0x051aU),
		ioread32(g_hw.dmt_base + 0x0880U));

	cap_n = atomic_read(&g_irq_vdsl_soc_count);
	if (cap_n > (int)ECNT_VDSL_SOC_CAP)
		cap_n = (int)ECNT_VDSL_SOC_CAP;

	for (s = 0; s < cap_n; s++) {
		u32 cw = g_irq_vdsl_soc_c20[s];
		bool found = false;

		for (i = 0; i < top_n; i++) {
			if (top_w[i] == cw) {
				top_c[i]++;
				found = true;
				break;
			}
		}
		if (!found) {
			if (top_n < 8) {
				top_w[top_n] = cw;
				top_c[top_n] = 1U;
				top_n++;
			} else {
				int min_i = 0;

				for (j = 1; j < 8; j++)
					if (top_c[j] < top_c[min_i]) min_i = j;
				if (top_c[min_i] > 0U) top_c[min_i]--;
				else { top_w[min_i] = cw; top_c[min_i] = 1U; }
			}
		}
	}
	for (i = 0; i < top_n; i++) {
		for (j = i + 1; j < top_n; j++) {
			if (top_c[j] > top_c[i]) {
				u32 tw = top_w[i], tc = top_c[i];

				top_w[i] = top_w[j]; top_c[i] = top_c[j];
				top_w[j] = tw; top_c[j] = tc;
			}
		}
	}
	pr_info("econet_dmt_open: M35_HIST cap=%d irq=%d 0=%08x(%u) 1=%08x(%u) 2=%08x(%u) 3=%08x(%u) 4=%08x(%u) 5=%08x(%u) 6=%08x(%u) 7=%08x(%u)\n",
		cap_n, atomic_read(&g_irq_count),
		top_w[0], top_c[0], top_w[1], top_c[1], top_w[2], top_c[2], top_w[3], top_c[3],
		top_w[4], top_c[4], top_w[5], top_c[5], top_w[6], top_c[6], top_w[7], top_c[7]);

	/* 4096 sembol icin 1-bit akis (7e=1, 81=0) + q90 sayaci */
	if (cap_n >= 256) {
		int r;

		for (r = 0; r < 16; r++) {
			int base = r * 256, k, q90 = 0;
			char hbuf[68];

			if (base + 256 > cap_n)
				break;
			for (k = 0; k < 64; k++) {
				u8 nib = 0U;
				int b;

				for (b = 0; b < 4; b++) {
					u8 x = (u8)(g_irq_vdsl_soc_c20[base + k * 4 + b] & 0xffU);

					if (x == 0x7eU)
						nib |= (u8)(1U << (3 - b));
					else if (x != 0x81U)
						q90++;
				}
				hbuf[k] = "0123456789abcdef"[nib];
			}
			hbuf[64] = '\0';
			pr_info("econet_dmt_open: M35_B[%d] s=%04d %s q90=%d\n", r, base, hbuf, q90);
		}
	}

	/* TX sirasinda 0x7e/0x81/0x17/0xe8 disi herhangi bir sembol varsa ilk 16 ornegi bas */
	{
		int ocnt = 0;

		for (s = 0; s < cap_n && ocnt < 16; s++) {
			u32 cw = g_irq_vdsl_soc_c20[s];
			u8 b0 = (u8)(cw & 0xffU);

			if (b0 != 0x7eU && b0 != 0x81U && b0 != 0x17U && b0 != 0xe8U) {
				pr_info("econet_dmt_open: M35_OTH[%02d] s=%04d sym=%03u raw=%08x c24=%08x\n",
					ocnt, s, g_irq_vdsl_soc_sym[s], cw, g_irq_vdsl_soc_c24[s]);
				ocnt++;
			}
		}
		pr_info("econet_dmt_open: M35_OTH_SHOWN=%d\n", ocnt);
	}

	if (rx) {
		m34h_decode_masked(cap_n, rx, 0U, "M0");
		m34h_decode_masked(cap_n, rx, top_w[0] ^ 0x81818181U, "T0_81");
		m34h_decode_masked(cap_n, rx, top_w[0] ^ 0x7e7e7e7eU, "T0_7E");
		m34j_ldm5_scan(cap_n, rx, 0U, "M0");
		m34j_ldm5_scan(cap_n, rx, top_w[0] ^ 0x81818181U, "T0_81");
		kfree(rx);
	}
}

static void m30_run_vdsl2_disc(void)
{
	u8 p10_diff = 0;
	u32 p5d_ok = 0, p5d_err = 0;
	int rc, it, s;
	bool cd1_active = false;
	struct ecnt_vdsl2_soc_rx *rx = NULL;

	m23_run_stock_ghs(true, true);
	if (g_irq_ghs_phase != 9U) {
		pr_info("econet_dmt_open: M30_ABORT ghs_phase=%u\n", g_irq_ghs_phase);
		return;
	}
	rc = ecnt_vdsl_hw_enter_17a_quiet1(&g_hw, &p10_diff, &p5d_ok, &p5d_err);
	pr_info("econet_dmt_open: M34H_ENTER rc=%d p10=%u p5d=%u/%u\n", rc, p10_diff, p5d_ok, p5d_err);
	if (rc)
		return;
	rx = kzalloc(sizeof(*rx), GFP_KERNEL);

	for (it = 0; it < 120; it++) {
		u32 afe;

		msleep(15);
		afe = ioread32(g_hw.dmt_base + 0x0808);
		if (!cd1_active && it >= 10 && ((afe & 0xffffU) > 0x2b00U || it == 65)) {
			u8 chdly_fsm = 0xffU;
			u32 chdly_idx = 0U;
			int cap_n = 0, w, i, j;
			u32 top_w[8] = { 0 };
			u32 top_c[8] = { 0 };
			int top_n = 0;

			cd1_active = true;
			{
				static const struct { const char *t; u8 p, o7, o3; } cases[] = {
					{ "P8_01",  8U, 0U, 1U },
					{ "P4_11",  4U, 1U, 1U },
					{ "P10_01", 10U, 0U, 1U },
				};
				int ci, eq, best_eq = -1, best_ci = 0;

				/* Stok Vdsl2RQuiet1 sirasi (L413309 -> L413315 -> L413326 -> L413332):
				 * 1) HwFeqTrnCycleCnt(20, 20) + HwFeqTrnPatGen(10)
				 * 2) HwTeqNegChdlyAddCe(0) + HwTeqChdlyCalc(1) -> fsm==0 -> 0
				 * 3) HwFeqTrnPatGen(8) + InitFeqCoeffStepSizeRam(1) + UCalc(1->0)
				 * 4) HwFeqPllActFeqFilt(1) + OpMode(0x0700=0, 0x3000=1)
				 */
				/* M34m: chdly=0x01000003 (M34j/M34k: eq4=4096/4096!) garantilemek icin 8 deneme + FEQ yeniden egitim */
				{
					int tr;

					for (tr = 0; tr < 8; tr++) {
						iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
						iowrite8(10U, g_hw.dmt_base + 0x0a0bU);
						msleep(5);
						ecnt_vdsl_hw_run_teq_chdly(&g_hw, &chdly_fsm, &chdly_idx);
						ecnt_vdsl_hw_train_cd1_feq_pat(&g_hw, 128U, 8U);
						iowrite32(0x00140014U, g_hw.dmt_base + 0x0a14U);
						iowrite8(1U, g_hw.dmt_base + 0x0a33U);
						iowrite8(0U, g_hw.dmt_base + 0x0a0fU);
						iowrite8(1U, g_hw.dmt_base + 0x0a0eU);
						msleep(8);
						{
							/* M34n: PLL snapshot & Showtime ac0/ac8 (BitMode=0, FORMAT=3, Ki/Kp=7) */
							pr_info("econet_dmt_open: M34N_PLL_PRE tr=%d ac0=%08x ac4=%08x ac8=%08x acc=%08x ad8=%08x adc=%08x\n",
								tr,
								ioread32(g_hw.dmt_base + 0x0ac0U), ioread32(g_hw.dmt_base + 0x0ac4U),
								ioread32(g_hw.dmt_base + 0x0ac8U), ioread32(g_hw.dmt_base + 0x0accU),
								ioread32(g_hw.dmt_base + 0x0ad8U), ioread32(g_hw.dmt_base + 0x0adcU));
							iowrite32(0x0000ccccU, g_hw.dmt_base + 0x0a18U);
							ecnt_vdsl_hw_write_pll_cfg(&g_hw, 0U, 3U, 0U, 1U);
							ecnt_vdsl_hw_write_pll_loop(&g_hw, 0U, 0U, 7U);
							msleep(40);
							{
								int eq_chk = m34j_probe("TRY", 4U, 1U, 1U);
								pr_info("econet_dmt_open: M34N_TRY tr=%d fsm=%u chdly=%08x ac0=%08x ac4=%08x ac8=%08x acc=%08x eq4=%d\n",
									tr, chdly_fsm, chdly_idx,
									ioread32(g_hw.dmt_base + 0x0ac0U), ioread32(g_hw.dmt_base + 0x0ac4U),
									ioread32(g_hw.dmt_base + 0x0ac8U), ioread32(g_hw.dmt_base + 0x0accU), eq_chk);
								if (eq_chk >= 48)
									break;
							}
						}
					}
				}
				pr_info("econet_dmt_open: M34J_START it=%d fsm=%u chdly=%08x afe=%08x teq=%08x ac4=%08x acc=%08x c30=%08x\n",
					it, chdly_fsm, chdly_idx, afe,
					ioread32(g_hw.dmt_base + 0x0958U),
					ioread32(g_hw.dmt_base + 0x0ac4U),
					ioread32(g_hw.dmt_base + 0x0accU),
					ioread32(g_hw.dmt_base + 0x0c30U));

				for (ci = 0; ci < (int)ARRAY_SIZE(cases); ci++) {
					eq = m34j_probe(cases[ci].t, cases[ci].p, cases[ci].o7, cases[ci].o3);
					if (eq > best_eq) {
						best_eq = eq;
						best_ci = ci;
					}
				}
				/* M34k: P10 sadece 00/ff/55/aa veriyor; P4_11 (ci=5) 7e7e7e7e/81818181 (58/64!) verdi! */
				best_ci = 1; /* P4_11: pat=4, op=1/1 */
				pr_info("econet_dmt_open: M34J_PICK tag=%s p=%u op=%u/%u eq4=%d\n",
					cases[best_ci].t, cases[best_ci].p, cases[best_ci].o7, cases[best_ci].o3, best_eq);
				iowrite8(cases[best_ci].p, g_hw.dmt_base + 0x0a0bU);
				iowrite8(cases[best_ci].o7, g_hw.dmt_base + 0x0a0fU);
				iowrite8(cases[best_ci].o3, g_hw.dmt_base + 0x0a0eU);
			}
			/* M34j: secilen op07/op30 korunuyor */
			iowrite8(0U, g_hw.dmt_base + 0x0c38U);
			iowrite8(0U, g_hw.dmt_base + 0x0c39U);
			iowrite32(0x00000000U, g_hw.dmt_base + 0x0c00U);
			iowrite32(0x00000000U, g_hw.dmt_base + 0x0c08U);
			atomic_set(&g_irq_count, 0);
			atomic_set(&g_irq_first_sym, -1);
			atomic_set(&g_irq_last_sym, -1);
			atomic_set(&g_irq_vdsl_soc_count, 0);
			g_irq_vdsl_soc_last_sym = -1;
			g_irq_dpsk_armed = false;
			g_irq_ghs_active = false;
			g_irq_use_stock_ack = true;
			g_irq_vdsl_soc_armed = true;

			(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
			ecnt_irq_enable_once(g_irq_num);
			ecnt_ghs_hw_set_single_int_mask(&g_hw);
			ecnt_dmt_kick_set(true);

			for (w = 0; w < 130; w++) {
				msleep(10);
				if (!g_irq_vdsl_soc_armed)
					break;
			}
			ecnt_dmt_kick_set(false);
			if (g_irq_vdsl_soc_armed) {
				g_irq_vdsl_soc_armed = false;
				ecnt_hal_set_int_mask_all(&g_hw, false);
				ecnt_irq_disable_once(g_irq_num);
			}
			cap_n = atomic_read(&g_irq_vdsl_soc_count);
			if (cap_n > (int)ECNT_VDSL_SOC_CAP)
				cap_n = (int)ECNT_VDSL_SOC_CAP;

			/* 1) En sik gorulen 8 c20 kelimesini (heavy-hitter histogram) bul */
			for (s = 0; s < cap_n; s++) {
				u32 cw = g_irq_vdsl_soc_c20[s];
				bool found = false;

				for (i = 0; i < top_n; i++) {
					if (top_w[i] == cw) {
						top_c[i]++;
						found = true;
						break;
					}
				}
				if (!found) {
					if (top_n < 8) {
						top_w[top_n] = cw;
						top_c[top_n] = 1U;
						top_n++;
					} else {
						int min_i = 0;

						for (j = 1; j < 8; j++)
							if (top_c[j] < top_c[min_i]) min_i = j;
						if (top_c[min_i] > 0U) top_c[min_i]--;
						else { top_w[min_i] = cw; top_c[min_i] = 1U; }
					}
				}
			}
			/* Azalan sirala */
			for (i = 0; i < top_n; i++) {
				for (j = i + 1; j < top_n; j++) {
					if (top_c[j] > top_c[i]) {
						u32 tw = top_w[i], tc = top_c[i];

						top_w[i] = top_w[j]; top_c[i] = top_c[j];
						top_w[j] = tw; top_c[j] = tc;
					}
				}
			}
			pr_info("econet_dmt_open: M34H_HIST cap=%d irq=%d 0=%08x(%u) 1=%08x(%u) 2=%08x(%u) 3=%08x(%u) 4=%08x(%u) 5=%08x(%u) 6=%08x(%u) 7=%08x(%u)\n",
				cap_n, atomic_read(&g_irq_count),
				top_w[0], top_c[0], top_w[1], top_c[1], top_w[2], top_c[2], top_w[3], top_c[3],
				top_w[4], top_c[4], top_w[5], top_c[5], top_w[6], top_c[6], top_w[7], top_c[7]);
			pr_info("econet_dmt_open: M34N_PLL_POST ac0=%08x ac4=%08x ac8=%08x acc=%08x ad8=%08x adc=%08x\n",
				ioread32(g_hw.dmt_base + 0x0ac0U), ioread32(g_hw.dmt_base + 0x0ac4U),
				ioread32(g_hw.dmt_base + 0x0ac8U), ioread32(g_hw.dmt_base + 0x0accU),
				ioread32(g_hw.dmt_base + 0x0ad8U), ioread32(g_hw.dmt_base + 0x0adcU));

			{
				int dcnt = 0;
				u32 dmask = (top_n > 0) ? (top_w[0] ^ 0x81818181U) : 0U;
				u32 last_val = 0x81818181U;

				if (top_n > 0 && (top_w[0] == 0x81818181U || top_w[0] == 0x7e7e7e7eU))
					dmask = 0U;
				for (s = 0; s < cap_n && dcnt < 64; s++) {
					u32 rv = g_irq_vdsl_soc_c20[s];
					u32 uv = rv ^ dmask;

					if (uv != 0x81818181U && uv != 0x7e7e7e7eU && uv != last_val) {
						pr_info("econet_dmt_open: M34I_DATA[%02d] s=%04d sym=%03u raw=%08x um=%08x\n",
							dcnt, s, (u32)g_irq_vdsl_soc_sym[s], rv, uv);
						dcnt++;
						last_val = uv;
					} else if (uv == 0x81818181U || uv == 0x7e7e7e7eU) {
						last_val = uv;
					}
				}
				pr_info("econet_dmt_open: M34I_DATA_TOTAL=%d dmask=%08x\n", dcnt, dmask);
			}
			{
				/* M34k: 0x7e/0x81 RLE (0..4095) + raw b0 gecisleri (4096 sembolde tum cerceve sinirlari!) */
				char rle[240];
				int rpos = 0, run_n = 1, rcnt = 0;
				u8 cur_b = (u8)(g_irq_vdsl_soc_c20[0] & 0xffU);
				for (s = 1; s < cap_n && rcnt < 40 && rpos < (int)sizeof(rle) - 12; s++) {
					u8 b = (u8)(g_irq_vdsl_soc_c20[s] & 0xffU);
					if (b == cur_b) {
						run_n++;
					} else {
						rpos += scnprintf(rle + rpos, sizeof(rle) - rpos, "%02x:%d ", cur_b, run_n);
						cur_b = b;
						run_n = 1;
						rcnt++;
					}
				}
				rpos += scnprintf(rle + rpos, sizeof(rle) - rpos, "%02x:%d", cur_b, run_n);
				pr_info("econet_dmt_open: M34K_RLE %s\n", rle);
				/* Ayrica s=0..4095 icindeki tum non-(7e,81) sembol sayisini bas */
				{
					int n7e = 0, n81 = 0, noth = 0, neq4 = 0, o_pr = 0;
					for (s = 0; s < cap_n; s++) {
						u32 rv = g_irq_vdsl_soc_c20[s];
						u8 b0 = (u8)rv, b1 = (u8)(rv >> 8), b2 = (u8)(rv >> 16), b3 = (u8)(rv >> 24);
						if (b0 == b1 && b1 == b2 && b2 == b3) neq4++;
						if (rv == 0x7e7e7e7eU) n7e++;
						else if (rv == 0x81818181U) n81++;
						else {
							noth++;
							if (o_pr < 12) {
								pr_info("econet_dmt_open: M34K_OTH[%02d] s=%04d sym=%03u raw=%08x c24=%08x\n",
									o_pr, s, (u32)g_irq_vdsl_soc_sym[s], rv, g_irq_vdsl_soc_c24[s]);
								o_pr++;
							}
						}
					}
					pr_info("econet_dmt_open: M34K_STAT cap=%d eq4=%d 7e=%d 81=%d oth=%d\n",
						cap_n, neq4, n7e, n81, noth);
					/* M34l: 4096 sembolun tamami icin 1-bit/sembol (7e=1, 81=0) + +-90 (17/e8) maskesi
					 * ve byte-level (0x7e/0x81) degil bit-level HDLC (rep=1..5) + tam hex dokum! */
					{
						/* 4096 bit = 512 bayt; ilk 4096 sembolu 16x32 bayt yerine 16 satir x 32 bayt degil
						 * sadece gecis bolgesini (0..4095 icindeki ilk 81 gorulen yerden itibaren 2048 sembol = 256 bayt!) bas! */
						int first_nz = 0, r;
						int rep, inv, ph;
						int best_rep = 0, best_inv = 0, best_ph = 0;
						u32 best_ok = 0, best_bad = 0, best_flg = 0;

						for (s = 0; s < cap_n; s++) {
							u32 v = g_irq_vdsl_soc_c20[s];
							if (v == 0x81818181U || (s > 0 && v != g_irq_vdsl_soc_c20[0])) {
								first_nz = s;
								break;
							}
						}
						/* Gecis noktasindan 16 sembol geriden basla */
						first_nz = (first_nz > 16) ? (first_nz - 16) : 0;
						pr_info("econet_dmt_open: M34L_FIRST81=%d cap=%d\n", first_nz, cap_n);

						/* 2048 sembolluk (256 bayt) bit-dizisi: 7e->1, 81->0, 17->1(rot+), e8->0(rot-) */
						for (r = 0; r < 16; r++) {
							char hbuf[128], qbuf[40];
							int hp = 0, qp = 0, bi, qcnt = 0;
							int base = first_nz + r * 256;

							if (base >= cap_n)
								break;
							for (bi = 0; bi < 32; bi++) {
								u8 bv = 0;
								int bj;

								for (bj = 0; bj < 8; bj++) {
									int p = base + bi * 8 + bj;
									u32 rv = (p < cap_n) ? g_irq_vdsl_soc_c20[p] : 0x7e7e7e7eU;
									u8 b0 = (u8)rv;

									if (b0 == 0x7eU)
										bv |= (u8)(1U << (7 - bj));
									else if (b0 == 0x17U || b0 == 0xe8U)
										qcnt++;
								}
								hp += scnprintf(hbuf + hp, sizeof(hbuf) - hp, "%02x", bv);
							}
							qp = scnprintf(qbuf, sizeof(qbuf), "q90=%d", qcnt);
							pr_info("econet_dmt_open: M34L_B[%d] s=%04d %s %s\n", r, base, hbuf, qbuf);
						}

						/* 4096 sembol uzerinde 0x7e=1 / 0x81=0 rep=1..6, inv=0/1, ph=0..rep-1 bit-stuffed HDLC/FCS-16 tara! */
						for (rep = 1; rep <= 6; rep++) {
							for (inv = 0; inv < 2; inv++) {
								for (ph = 0; ph < rep; ph++) {
									u8 sr = 0, outb = 0;
									int obit = 0, ones = 0, in_fr = 0;
									u32 flg = 0, okc = 0, badc = 0;
									u8 fbuf[64];
									int flen = 0;

									for (s = ph; s + rep <= cap_n; s += rep) {
										int j, c1 = 0, c0 = 0;
										int bit;

										for (j = 0; j < rep; j++) {
											u8 b0 = (u8)g_irq_vdsl_soc_c20[s + j];
											if (b0 == 0x7eU) c1++;
											else if (b0 == 0x81U) c0++;
										}
										if (c1 + c0 == 0)
											continue;
										bit = (c1 >= c0) ? 1 : 0;
										if (inv) bit ^= 1;
										sr = (u8)((sr >> 1) | (bit << 7));
										if (sr == 0x7eU) {
											flg++;
											if (in_fr && flen >= 4) {
												u16 fcs = 0xffffU;
												int fi, fb;

												for (fi = 0; fi < flen; fi++) {
													fcs ^= fbuf[fi];
													for (fb = 0; fb < 8; fb++)
														fcs = (fcs & 1U) ? ((fcs >> 1) ^ 0x8408U) : (fcs >> 1);
												}
												if (fcs == 0xf0b8U) {
													okc++;
													pr_info("econet_dmt_open: M34L_FCS_OK rep=%d inv=%d ph=%d len=%d b=%*ph\n",
														rep, inv, ph, flen, flen < 24 ? flen : 24, fbuf);
												} else {
													badc++;
												}
											}
											in_fr = 1; flen = 0; obit = 0; outb = 0; ones = 0;
											continue;
										}
										if (!in_fr)
											continue;
										if (ones == 5) {
											if (bit == 0) { ones = 0; continue; }
											in_fr = 0; flen = 0; ones = 0; continue;
										}
										ones = bit ? (ones + 1) : 0;
										if (bit) outb |= (u8)(1U << obit);
										obit++;
										if (obit == 8) {
											if (flen < (int)sizeof(fbuf))
												fbuf[flen++] = outb;
											obit = 0; outb = 0;
										}
									}
									if (okc > best_ok || (okc == best_ok && flg > best_flg)) {
										best_ok = okc; best_bad = badc; best_flg = flg;
										best_rep = rep; best_inv = inv; best_ph = ph;
									}
								}
							}
						}
						pr_info("econet_dmt_open: M34L_HDLC_BIT best=rep%d/inv%d/ph%d flg=%u fcs=%u/%u\n",
							best_rep, best_inv, best_ph, best_flg, best_ok, best_bad);
					}
				}
			}
			/* 2) Ham ilk 32 benzersiz gecisi bas (O-SIGNATURE penceresini gozle de gorelim!) */
			{
				int chg = 0;
				u32 prev = 0;
				u32 m_mode = top_w[0] ^ 0x81818181U;

				for (s = 0; s < cap_n && chg < 32; s++) {
					u32 cw = g_irq_vdsl_soc_c20[s];

					if (s == 0 || cw != prev) {
						pr_info("econet_dmt_open: M34H_R[%02d] s=%04d sym=%03u raw=%08x um=%08x c24=%08x\n",
							chg, s, g_irq_vdsl_soc_sym[s], cw, cw ^ m_mode, g_irq_vdsl_soc_c24[s]);
						prev = cw;
						chg++;
					}
				}
			}

			/* 3) mask=0, mask=top[0]^0x81818181, mask=top[0]^0x7e7e7e7e, mask=top[0]^0x00, mask=top[1]^0x81818181 uzerinde HDLC/FCS-16 coz! */
			m34h_decode_masked(cap_n, rx, 0U, "M0");
			m34h_decode_masked(cap_n, rx, top_w[0] ^ 0x81818181U, "T0_81");
			m34h_decode_masked(cap_n, rx, top_w[0] ^ 0x7e7e7e7eU, "T0_7E");
			if (top_n > 1)
				m34h_decode_masked(cap_n, rx, top_w[1] ^ 0x81818181U, "T1_81");
			m34j_ldm5_scan(cap_n, rx, 0U, "M0");
			m34j_ldm5_scan(cap_n, rx, top_w[0] ^ 0x81818181U, "T0_81");
			break;
		}
	}
	kfree(rx);
}

static u32 m21_diag_read_sync(struct ecnt_dmt_hw *hw, u16 idx);

/*
 * M25: Stok GhsSymDetA43 birebir komsu-ton SNR oran testi.
 * Her 3 ton icin E_tone >> shift > (E_left/2 + E_right/2) ve E_tone > min_e
 * kosulunu saglayan ton sayisini dondurur (stok esik: >= 2/3).
 *   A43: (40,39,41), (56,55,57), (64,63,65), shift=4 (16x = +12 dB)
 *   B43: (72,71,73), (88,87,89), (96,95,97), shift=4 (16x = +12 dB)
 *   V43: (257,256,258), (383,382,384), (511,510,509), shift=9 (512x = +27 dB)
 */
static u8 m23_check_triplet_snr(struct ecnt_dmt_hw *hw, const u16 tbl[9],
				u8 shift, u32 min_e, u32 out_e[3])
{
	u8 i, hits = 0U;

	for (i = 0; i < 3U; i++) {
		u32 ec = m21_diag_read_sync(hw, tbl[i * 3U + 0U]);
		u32 el = m21_diag_read_sync(hw, tbl[i * 3U + 1U]);
		u32 er = m21_diag_read_sync(hw, tbl[i * 3U + 2U]);
		u32 nbr = (el >> 1) + (er >> 1);

		out_e[i] = ec;
		if (ec > min_e && (ec >> shift) > nbr)
			hits++;
	}
	return hits;
}

static void m23_run_stock_ghs(bool cold_bank, bool fast_handoff)
{
	struct ecnt_afe_ghs_report afe_rpt;
	u32 d40 = 0, d56 = 0, d64 = 0;
	u32 d72 = 0, d88 = 0, d96 = 0;
	u32 d257 = 0, d383 = 0, d511 = 0;
	u32 rxt72, c18, c1c, afe_max;
	u16 pilot = ECNT_GHS_B43C_TONE2;
	u8 sel_mode = 1U; /* 0=A43(64), 1=B43(96), 2=V43(257) */
	u8 dpsk_sel = 0U; /* s1[21283]: 1=A43(m1), 0=B43/V43(m0) */
	u8 rx_gain_step = 0U;
	bool hit = false;
	u8 nxt_pg;
	int rc, it, k;

	/* 0. Temiz baslangic: LPBK kapali, IRQ maskeli, PLL kapali, FIFO temiz */
	ecnt_dmt_kick_set(false);
	g_irq_dpsk_armed = false;
	g_irq_ghs_active = false;
	g_irq_ghs_phase = 0U;
	ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	iowrite8(0U, g_hw.dmt_base + 0x0ac3); /* HwPll(0) */
	iowrite8(0U, g_hw.dmt_base + 0x0ac2); /* HwPllHoldOver(0) */
	/* Showtime sonsuz durumundan (0x80c00041) cikmak icin HwSymGenBreakState(0x050b=1) */
	iowrite8(1U, g_hw.dmt_base + 0x050b);
	msleep(2);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	iowrite8(0U, g_hw.dmt_base + ECNT_DMT_DIAG_INT_PERIOD); /* 0x0c0b = 0 */

	/* 1. Stok HwSysReset (cold_bank=true ise dmtBankSet 200ms dahil) */
	rc = ecnt_ghs_hw_sys_reset_stock(&g_hw, cold_bank);
	pr_info("econet_dmt_open: M23_SYSRST cold=%d rc=%d\n", cold_bank, rc);

	/* 2. Stok EN751221 AFE: HwInit + Cfg + SetDslMode(6) + SetRxGain(1,0,1) + DAC(11) + DTTune */
	rc = ecnt_afe_init_en751221_vdsl_ghs(&g_hw, &afe_rpt);
	pr_info("econet_dmt_open: M23_AFE rc=%d 2e=%02x p10_diff=%u p10=(%08x,%08x,%08x) p5d=%u/%u rb=(01=%02x,04=%02x,06=%02x,09=%02x,0a=%02x,12=%02x,13=%02x,19=%02x,1a=%02x)\n",
		rc, afe_rpt.reg_2e, afe_rpt.p10_diff,
		afe_rpt.p10_00, afe_rpt.p10_05, afe_rpt.p10_0a,
		afe_rpt.p5d_ok, afe_rpt.p5d_err,
		afe_rpt.rb_01, afe_rpt.rb_04, afe_rpt.rb_06,
		afe_rpt.rb_09, afe_rpt.rb_0a, afe_rpt.rb_12,
		afe_rpt.rb_13, afe_rpt.rb_19, afe_rpt.rb_1a);

	/* 3. Showtime Window kalintisini temizle + tam stok GhsDmtReset(VDSL2/s3[929]==1) */
	iowrite32(0x00000000U, g_hw.dmt_base + 0x0780);
	iowrite32(0x00000000U, g_hw.dmt_base + 0x0794);
	iowrite32(0x00000000U, g_hw.dmt_base + 0x07a0);
	iowrite32(0x00000000U, g_hw.dmt_base + 0x07a4);
	rc = ecnt_ghs_hw_reset_dmt_stock(&g_hw, true);

	/* 4. Silikon varsayilan B43/A43 ton korelatorlari (257/383/511 yalnizca tespit edilirse!) */
	ecnt_ghs_hw_init_tones(&g_hw, ECNT_GHS_B43C_TONE0,
			       ECNT_GHS_B43C_TONE1, ECNT_GHS_B43C_TONE2);
	iowrite16(ECNT_GHS_A43C_TONE1, g_hw.dmt_base + 0x0c50);
	iowrite16(ECNT_GHS_A43C_TONE0, g_hw.dmt_base + 0x0c52);
	iowrite16(ECNT_GHS_A43C_TONE2, g_hw.dmt_base + 0x0c56);

	/* 5. HwFeqTblCheck yontemiyle RX_FEQ_TBL dogrulamasi */
	iowrite8(0U, g_hw.dmt_base + 0x0a7b);
	iowrite8(1U, g_hw.dmt_base + 0x0a7a);
	rxt72 = ioread32(g_hw.dmt_base + 0x8000U + 72U * 4U);
	iowrite8(0U, g_hw.dmt_base + 0x0a7a);
	pr_info("econet_dmt_open: M23_DMT_RST rc=%d rxt72=%08x mode=%02x fft=%08x/%08x ifft=%08x/%08x txf=%08x pwr=%08x\n",
		rc, rxt72, ioread8(g_hw.dmt_base + 0x0017),
		ioread32(g_hw.dmt_base + 0x0580), ioread32(g_hw.dmt_base + 0x0584),
		ioread32(g_hw.dmt_base + 0x05c0), ioread32(g_hw.dmt_base + 0x05c4),
		ioread32(g_hw.dmt_base + 0x0888), ioread32(g_hw.dmt_base + 0x0898));

	/* 6. TX_QAM (0xc000): Stok GhsTxTabSetInit (A43 + B43 + V43) yukle + page-swap */
	nxt_pg = m23_load_multi_tones_and_swap(&g_hw);

	/* 7. Stok GhsRTonesReq: mode=3, dpsk=0, IntPeriod=3; tek HwSymGenToneReq + C-TONES taramasi */
	ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
	ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
	iowrite8(ECNT_GHS_DIAG_MODE_RTONES, g_hw.dmt_base + ECNT_DMT_DIAG_MODE);
	iowrite8(0U, g_hw.dmt_base + ECNT_DMT_DIAG_DPSK_CTRL);
	iowrite8(ECNT_GHS_INT_PERIOD_RTONES, g_hw.dmt_base + ECNT_DMT_DIAG_INT_PERIOD);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);

	for (it = 0; it < 20 && !hit; it++) {
		static const u16 tbl_a43[9] = { 40, 39, 41, 56, 55, 57, 64, 63, 65 };
		static const u16 tbl_b43[9] = { 72, 71, 73, 88, 87, 89, 96, 95, 97 };
		static const u16 tbl_v43[9] = { 257, 256, 258, 383, 382, 384, 511, 510, 509 };
		u32 ea[3], eb[3], ev[3];
		u8 ha, hb, hv;
		bool ovf;

		for (k = 0; k < 8; k++) {
			/* SymGen state FIFO derinligi 8: >= 4 bos yer varken 69-sembol (17.25ms) R-TONES-REQ besle */
			if (ecnt_hal_symgen_free_state_size(&g_hw) >= 4U)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(15);
		}
		ha = m23_check_triplet_snr(&g_hw, tbl_a43, 4U, 0x4000U, ea);
		hb = m23_check_triplet_snr(&g_hw, tbl_b43, 4U, 0x4000U, eb);
		hv = m23_check_triplet_snr(&g_hw, tbl_v43, 9U, 0x10000U, ev);
		d40 = ea[0]; d56 = ea[1]; d64 = ea[2];
		d72 = eb[0]; d88 = eb[1]; d96 = eb[2];
		d257 = ev[0]; d383 = ev[1]; d511 = ev[2];
		c1c = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_FFT_OVF);
		afe_max = ioread32(g_hw.dmt_base + 0x0808);
		pr_info("econet_dmt_open: M23_POLL it=%d afe=%08x c1c=%08x s0=%08x sf=%u tx=(%08x/%08x/%08x/%08x/%08x) | a43=%x/%x/%x(%u) b43=%x/%x/%x(%u) v43=%x/%x/%x(%u)\n",
			it, afe_max, c1c,
			ioread32(g_hw.dmt_base + 0x0500),
			ecnt_hal_symgen_free_state_size(&g_hw),
			ioread32(g_hw.dmt_base + 0x0430),
			ioread32(g_hw.dmt_base + 0x05dc),
			ioread32(g_hw.dmt_base + 0x0788),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x1480),
			d40, d56, d64, ha, d72, d88, d96, hb, d257, d383, d511, hv);

		/* Stok GhsSelectRxAfeGain: FFTInterOverflow veya RX peak > 29000 -> once kazanci dusur, tasmali hit alma */
		ovf = ((c1c & BIT(3)) != 0U) || ((afe_max & 0xffffU) > 29000U);
		if (ovf) {
			if (rx_gain_step < 4U) {
				rx_gain_step++;
				if (rx_gain_step <= 3U)
					ecnt_afe_reduce_rx_gain_step(&g_hw, rx_gain_step);
				else
					ecnt_vdsl_hw_set_rx_gain(&g_hw, 0x0800U);
				ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
				pr_info("econet_dmt_open: M23_RXGAIN_STEP step=%u afe=%08x c1c=%08x\n",
					rx_gain_step, afe_max, c1c);
			} else {
				ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			}
			continue;
		}

		if (hb >= 2U) {
			sel_mode = 1U;
			pilot = ECNT_GHS_B43C_TONE2;
			dpsk_sel = 0U;
			hit = true;
		} else if (ha >= 2U) {
			sel_mode = 0U;
			pilot = ECNT_GHS_A43C_TONE2;
			dpsk_sel = 1U;
			hit = true;
		} else if (hv >= 2U) {
			sel_mode = 2U;
			pilot = ECNT_GHS_V43_TONE0;
			dpsk_sel = 0U;
			hit = true;
			ecnt_ghs_hw_init_tones(&g_hw, ECNT_GHS_V43_TONE0,
					       ECNT_GHS_V43_TONE1,
					       ECNT_GHS_V43_TONE2);
		}
	}

	/*
	 * 8. Stok GhsRTonesReq+0xecc -> GhsRSilent1:
	 *    - HwSymGenClrFifo() ile tekrarli R-TONES-REQ'i KESIN durdur!
	 *    - HwDiagSetIntPeriod(0) (0x0c0b = 0: her 1 sembolde 1 kesme = 4000 Hz!)
	 *    - 1956 sembol (~489 ms) QUIET + FEQ(10 -> 42 -> 142 -> 1806 -> 1956) + PLL(fmt=3)
	 */
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	iowrite8(0U, g_hw.dmt_base + ECNT_DMT_DIAG_INT_PERIOD); /* 0x0c0b = 0! */
	ecnt_ghs_hw_tx_quiet_pg(&g_hw, 1956U, nxt_pg != 0U, false);

	msleep(3);                               /* ~10 sembol */
	iowrite32(0U, g_hw.dmt_base + 0x0a00);
	iowrite32(0U, g_hw.dmt_base + 0x0a04);
	iowrite32(0U, g_hw.dmt_base + 0x0a08);
	iowrite32(0U, g_hw.dmt_base + 0x0a0c);
	iowrite32(0U, g_hw.dmt_base + 0x0a10);
	iowrite8(0U, g_hw.dmt_base + 0x0a29);    /* HwFeqSetPilotNum(0) */
	iowrite16(pilot, g_hw.dmt_base + 0x0a2e);/* HwFeqSetPilot1Index(64/96/257) */
	iowrite8(0x20U, g_hw.dmt_base + 0x0a37); /* HwFeqSetUThreshold(0x20) */
	iowrite8(1U, g_hw.dmt_base + 0x0a35);    /* HwFeqSetStepSize(1, 0) */
	iowrite8(0U, g_hw.dmt_base + 0x0a36);
	iowrite8(1U, g_hw.dmt_base + 0x0a05);    /* HwFeqInitFeqCoeffStepSizeRam(1) */
	iowrite8(1U, g_hw.dmt_base + 0x0a06);    /* HwFeqUCalc(1, 0x3000) */
	iowrite8(1U, g_hw.dmt_base + 0x0a07);    /* HwFeqUCalc(1, 0x0700) */
	msleep(11);                              /* ~42 sembol */
	iowrite8(0U, g_hw.dmt_base + 0x0a07);    /* HwFeqUCalc(0, 0x0700) */
	iowrite8(0U, g_hw.dmt_base + 0x0a06);    /* HwFeqUCalc(0, 0x3000) */
	iowrite8(4U, g_hw.dmt_base + 0x0a0f);    /* HwFeqSetOpMode(0x0700, 4) */
	iowrite8(0U, g_hw.dmt_base + 0x0a0e);    /* HwFeqSetOpMode(0x3000, 0) */
	msleep(26);                              /* ~142 sembol */

	/* HwAfeEntry -> s1[21320]=128 -> HwPllFORMAT(3) */
	ecnt_ghs_hw_lock_carrier_pll(&g_hw, pilot, ECNT_GHS_PLL_FMT_VDSL);

	c18 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_SIG_DETECT);
	c1c = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_FFT_OVF);
	if (c1c & BIT(3)) {
		if (rx_gain_step < 3U) {
			rx_gain_step++;
			ecnt_afe_reduce_rx_gain_step(&g_hw, rx_gain_step);
		}
		ecnt_vdsl_hw_set_rx_gain(&g_hw, 0x0800U);
		msleep(10);
		pr_info("econet_dmt_open: M23_OVF_GUARD step=%u c1c=%08x -> %08x\n",
			rx_gain_step, c1c, ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_FFT_OVF));
		c1c = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_FFT_OVF);
	}

	/* Stok GhsRSilent1+0x124..0x140: 1806. sembolde 0x0a0f=0, 1956. sembolde 0x0a0e=0 */
	msleep(410);
	iowrite8(0U, g_hw.dmt_base + 0x0a0f);
	msleep(38);
	iowrite8(0U, g_hw.dmt_base + 0x0a0e);

	/*
	 * 9. Stok GhsRSilent1+0x6a8 -> GhsRTone1 -> GhsRFlag1 -> RX_CL:
	 *    - HwDiagSetDiagMode(0) + HwDiagDpsk(1)
	 *    - R-TONE1 (HwSymGenDpskSym(0) = 0x0080004a) gonder!
	 *    - IRQ-19 (IntPeriod=0, read-to-clear ACK) gercek zamanli 0x81 (C-GALF1)
	 *      yakalar yakalamaz 0x7e (R-FLAG1) basip CL (FCS-16) cercevesini alir!
	 */
	ecnt_hal_set_int_mask_all(&g_hw, false);
	g_irq_dpsk_armed = false;
	atomic_set(&g_irq_dpsk_count, 0);
	atomic_set(&g_irq_dpsk_drops, 0);
	g_irq_dpsk_last_sym = -1;
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_first_sym, -1);
	g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;

	ecnt_ghs_stock_dpsk_rx_init(&g_irq_ghs_dpsk, GHS_GALF_OCTET);
	ecnt_ghs_octet_hdlc_rx_init(&g_irq_ghs_hdlc);
	g_irq_ghs_mode = dpsk_sel;
	g_irq_ghs_tx_pg = (nxt_pg != 0U);
	g_irq_ghs_sym_pg = false;
	g_irq_ghs_galf_idx = -1;
	g_irq_ghs_fcs_idx = -1;
	g_irq_ghs_flag_tx = 0U;
	g_irq_ghs_mr_tx = 0U;
	g_irq_ghs_ack1_tx = 0U;
	g_irq_ghs_ack2_tx = 0U;
	g_irq_ghs_galf2_seen = 0U;
	g_irq_ghs_galf2_idx = -1;
	g_irq_ghs_done_idx = -1;
	g_irq_ghs_fast_handoff = fast_handoff;
	g_irq_ghs_phase = 1U;
	g_irq_use_stock_ack = true;
	/* M29: Standart ITU-T G.994.1 VDSL2 17a CLR -> CL -> MR -> DSLAM MS -> ACK(1) -> R-FLAG2 -> C-GALF2 */
	{
		size_t wlen = 0;

		g_irq_ghs_tx_len = 0U;
		g_irq_ghs_tx_pos = 0U;
		if (ecnt_ghs_build_itu_clr_vdsl2(g_irq_ghs_tx_buf,
						 sizeof(g_irq_ghs_tx_buf),
						 &wlen) == 0)
			g_irq_ghs_tx_len = (u16)wlen;

		wlen = 0;
		g_irq_ghs_mr_len = 0U;
		if (ecnt_ghs_build_itu_mr(0x02U, g_irq_ghs_mr_buf,
					  sizeof(g_irq_ghs_mr_buf),
					  &wlen) == 0)
			g_irq_ghs_mr_len = (u16)wlen;

		wlen = 0;
		g_irq_ghs_ack1_len = 0U;
		if (ecnt_ghs_build_itu_ack1(0x02U, g_irq_ghs_ack1_buf,
					    sizeof(g_irq_ghs_ack1_buf),
					    &wlen) == 0)
			g_irq_ghs_ack1_len = (u16)wlen;

		wlen = 0;
		g_irq_ghs_ack2_len = 0U;
		if (ecnt_ghs_build_itu_ack2(g_irq_ghs_ack2_buf,
					    sizeof(g_irq_ghs_ack2_buf),
					    &wlen) == 0)
			g_irq_ghs_ack2_len = (u16)wlen;
	}

	ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
	ecnt_hal_symgen_clr_fifo(&g_hw);
	ecnt_hal_symgen_flush_data_fifo(&g_hw);
	ecnt_ghs_hw_tx_rtone1(&g_hw, nxt_pg != 0U, false);

	/* Stok AdslInterrupt gibi 0x0004 read-to-clear ile bekleyen kesmeyi temizle */
	(void)ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_STATUS);
	g_irq_ghs_active = true;
	g_irq_dpsk_armed = true;
	ecnt_irq_enable_once(g_irq_num);
	ecnt_ghs_hw_set_single_int_mask(&g_hw);
	ecnt_dmt_kick_set(true);

	pr_info("econet_dmt_open: M23_ARMED cold=%d hit=%d mode=%u pilot=%u dpsk_sel=%u pll_fmt=%u c0b=%u c18=%08x c1c=%08x s0=%08x\n",
		cold_bank, hit, sel_mode, pilot, dpsk_sel,
		ioread8(g_hw.dmt_base + 0x0ac1),
		ioread8(g_hw.dmt_base + ECNT_DMT_DIAG_INT_PERIOD),
		c18, c1c, ioread32(g_hw.dmt_base + 0x0500));

	/* En fazla ~8.8s boyunca 32768 sembol (IntPeriod=0) veya tam el sikisma (done_idx+512) bekle */
	for (it = 0; it < 440; it++) {
		int cnt = atomic_read(&g_irq_dpsk_count);

		if (cnt >= (int)ECNT_IRQ_DPSK_CAP)
			break;
		if (g_irq_ghs_done_idx >= 0 &&
		    cnt >= g_irq_ghs_done_idx + (fast_handoff ? 32 : 512))
			break;
		msleep(20);
	}
	pr_info("econet_dmt_open: M23_DONE cnt=%d drops=%d ph=%u edges=%u bytes=%u galf=%u(idx=%d) galf2=%u(idx=%d) flag_tx=%u tx=%u/%u mr=%u ack1=%u ack2=%u flags=%u fcs_ok=%u(idx=%d,done=%d) bad_fcs=%u afe=%08x s0=%08x sf=%u\n",
		atomic_read(&g_irq_dpsk_count), atomic_read(&g_irq_dpsk_drops),
		g_irq_ghs_phase, g_irq_ghs_dpsk.edges_locked, g_irq_ghs_dpsk.bytes_out,
		g_irq_ghs_hdlc.galf_seen, g_irq_ghs_galf_idx,
		g_irq_ghs_galf2_seen, g_irq_ghs_galf2_idx, g_irq_ghs_flag_tx,
		g_irq_ghs_tx_pos, g_irq_ghs_tx_len, g_irq_ghs_mr_tx,
		g_irq_ghs_ack1_tx, g_irq_ghs_ack2_tx,
		g_irq_ghs_hdlc.flags_seen, g_irq_ghs_hdlc.fcs_ok_count, g_irq_ghs_fcs_idx,
		g_irq_ghs_done_idx, g_irq_ghs_hdlc.frames_bad_fcs,
		ioread32(g_hw.dmt_base + 0x0808),
		ioread32(g_hw.dmt_base + 0x0500),
		ecnt_hal_symgen_free_state_size(&g_hw));
}

static u32 m21_diag_read_sync(struct ecnt_dmt_hw *hw, u16 idx)
{
	if (idx > ECNT_DMT_DIAG_RAM_MAX_IDX)
		idx = ECNT_DMT_DIAG_RAM_MAX_IDX;
	iowrite16(idx, hw->dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
	msleep(1);
	return ioread32(hw->dmt_base + ECNT_DMT_DIAG_RAM_DATA);
}

static void m21_diag_scan_peak(struct ecnt_dmt_hw *hw, u16 *out_t, u32 *out_e)
{
	u16 i, pk_t = 0;
	u32 v = 0, pk_e = 0;

	for (i = 0; i < 512U; i++) {
		iowrite16(i, hw->dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
		usleep_range(320, 400);
		v = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		if (v > pk_e) {
			pk_e = v;
			pk_t = i;
		}
	}
	*out_t = pk_t;
	*out_e = pk_e;
}

static ssize_t ecnt_dmt_open_m2_cmd_write(struct file *file,
					    const char __user *buf,
					    size_t count, loff_t *ppos)
{
	char kbuf[64];
	u32 addr = 0, val = 0, val2 = 0;
	int rc;

	if (count >= sizeof(kbuf))
		return -EINVAL;
	if (copy_from_user(kbuf, buf, count))
		return -EFAULT;
	kbuf[count] = '\0';

	if (sysfs_streq(kbuf, "m35o_stock_trace")) {
		m35o_run_stock_trace();
		return count;
	}

	if (!g_hw.allow_hw_write)
		return -EPERM;

	if (sysfs_streq(kbuf, "soft_reset")) {
		rc = ecnt_hal_dmt_soft_reset(&g_hw);
		pr_info("econet_dmt_open: M2 soft_reset rc=%d\n", rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sscanf(kbuf, "afe_read %x", &addr) == 1) {
		g_last_afe_addr = addr;
		rc = ecnt_hal_afe_ext_read(&g_hw, addr, &val);
		g_last_afe_rc = rc;
		if (!rc)
			g_last_afe_val = val;
		pr_info("econet_dmt_open: M2 afe_read(0x%x) -> 0x%08x (rc=%d)\n",
			addr, val, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "afe_detect")) {
		struct ecnt_afe_info info;

		rc = ecnt_afe_detect(&g_hw, &info);
		if (!rc)
			pr_info("econet_dmt_open: AFE detect 2e=0x%x 00=0x%x 02=0x%x 04=0x%x en7556_hint=%d\n",
				info.reg_2e, info.reg_00, info.reg_02,
				info.reg_04, info.en7556_hint);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "afe_apply_slots")) {
		u8 diff = 0;

		rc = ecnt_afe_apply_vdsl_bridge_defaults(&g_hw, &diff);
		pr_info("econet_dmt_open: AFE apply_slots rc=%d mismatches=%u\n",
			rc, diff);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "afe_full_bridge")) {
		u8 diff = 0;

		rc = ecnt_afe_apply_full_vdsl_bridge(&g_hw, &diff);
		pr_info("econet_dmt_open: AFE full_bridge(0..14) rc=%d mismatches=%u max_val=0x%08x\n",
			rc, diff, ioread32(g_hw.dmt_base + ECNT_DMT_AFE_CLK_CFG));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "feq_pilot_en")) {
		rc = ecnt_vdsl_hw_enable_feq_pilot_path(&g_hw);
		pr_info("econet_dmt_open: FEQ_PILOT_EN rc=%d a00=0x%08x a28=0x%08x a34=0x%08x\n",
			rc,
			ioread32(g_hw.dmt_base + ECNT_DMT_FEQ_CTRL_W),
			ioread32(g_hw.dmt_base + ECNT_DMT_FEQ_PILOT_CFG_W),
			ioread32(g_hw.dmt_base + ECNT_DMT_FEQ_STEP_UTHR_W));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "rx_pipe_apply")) {
		rc = ecnt_vdsl_hw_apply_rx_pipeline_17a(&g_hw);
		pr_info("econet_dmt_open: RX_PIPE_APPLY rc=%d rxgain=0x%04x agcpwr=0x%08x teqmax=0x%08x\n",
			rc,
			ioread16(g_hw.dmt_base + ECNT_DMT_RXFLTR_GAIN_W + 2),
			ioread32(g_hw.dmt_base + ECNT_DMT_AGC_RX_PWR),
			ioread32(g_hw.dmt_base + ECNT_DMT_TEQ_OUT_MAX_VAL));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "dpsk_stream_arm")) {
		if (g_irq_num < 0)
			return -ENODEV;
		/* Once eski kesmeyi kapat, ring'i sifirla, DPSK=1 ac ve tekil IRQ 19'u 2048'e kur */
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: DPSK_STREAM_ARM cap=%u irq=%d mask=0x%08x (kick=160us)\n",
			ECNT_IRQ_DPSK_CAP, g_irq_num,
			ioread32(g_hw.dmt_base + ECNT_DMT_SYS_INT_MASK_W));
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_req_then_silent_a43lo")) {
		size_t i;
		u32 sg0, sg4;

		/* GhsSymDetA43 Tablo 3 (0x0c50/0x0c54): 40, 56, 64 */
		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, 40U, 56U, 64U, 0x0fffU);
		ecnt_ghs_hw_init_tones(&g_hw, 40U, 56U, 64U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		for (i = 0; i < 6; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		sg0 = ioread32(g_hw.dmt_base + 0x0500);
		sg4 = ioread32(g_hw.dmt_base + 0x0504);
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 64U, g_ghs_pll_fmt);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: GHS_REQ_THEN_SILENT_A43LO(40/56/64) armed sg0=0x%08x sg4=0x%08x kick=160us\n",
			sg0, sg4);
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_rtones_tx")) {
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		rc = ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		if (!rc)
			rc = ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
		pr_info("econet_dmt_open: GHS_RTONES_TX rc=%d qam=0x%08x txgain=0x%08x state_free=%u\n",
			rc, ioread32(g_hw.dmt_base + ECNT_DMT_QAM_RMS_4QAM_PWR),
			ioread32(g_hw.dmt_base + ECNT_DMT_TXFLTR_GAIN_W),
			ecnt_hal_symgen_free_state_size(&g_hw));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_req_then_silent_a43")) {
		size_t i;
		u32 sg0, sg4;

		/* Turkiye/TT VDSL2 canli Showtime'dan okunan A43 tonlari (72/88/96) */
		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, ECNT_GHS_A43_TONE0,
						 ECNT_GHS_A43_TONE1,
						 ECNT_GHS_A43_TONE2, 0x0fffU);
		ecnt_ghs_hw_init_tones(&g_hw, ECNT_GHS_A43_TONE0,
				       ECNT_GHS_A43_TONE1, ECNT_GHS_A43_TONE2);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		for (i = 0; i < 6; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		sg0 = ioread32(g_hw.dmt_base + 0x0500);
		sg4 = ioread32(g_hw.dmt_base + 0x0504);
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, ECNT_GHS_A43_TONE2, g_ghs_pll_fmt);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: GHS_REQ_THEN_SILENT_A43(72/88/96) armed sg0=0x%08x sg4=0x%08x sf=%u\n",
			sg0, sg4, ecnt_hal_symgen_free_state_size(&g_hw));
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_req_then_silent")) {
		size_t i;

		/* G.994.1 TDD sirasi: R-TONES-REQ (150ms) -> R-SILENT1 (QUIET + dinle) */
		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, ECNT_GHS_B43_TONE0,
						 ECNT_GHS_B43_TONE1,
						 ECNT_GHS_B43_TONE2, 0x0fffU);
		ecnt_ghs_hw_init_rtones(&g_hw);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		for (i = 0; i < 6; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, ECNT_GHS_B43_TONE0, g_ghs_pll_fmt);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: GHS_REQ_THEN_SILENT armed (quiet=1000, sf=%u, kick=160us)\n",
			ecnt_hal_symgen_free_state_size(&g_hw));
		return count;
	}
	if (sysfs_streq(kbuf, "afe_ext_dump")) {
		u32 a, vals[16];

		for (a = 0; a < 0x30; a += 16) {
			size_t j;

			for (j = 0; j < 16; j++) {
				vals[j] = 0xffU;
				ecnt_hal_afe_ext_read(&g_hw, a + (u32)j, &vals[j]);
			}
			pr_info("econet_dmt_open: AFE5D[%02x]: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
				a, vals[0] & 0xff, vals[1] & 0xff, vals[2] & 0xff, vals[3] & 0xff,
				vals[4] & 0xff, vals[5] & 0xff, vals[6] & 0xff, vals[7] & 0xff,
				vals[8] & 0xff, vals[9] & 0xff, vals[10] & 0xff, vals[11] & 0xff,
				vals[12] & 0xff, vals[13] & 0xff, vals[14] & 0xff, vals[15] & 0xff);
		}
		pr_info("econet_dmt_open: AFE_DIG 0804=%08x 0808=%08x 0868=%08x 0870=%08x 08c0=%08x 08c4=%08x\n",
			ioread32(g_hw.dmt_base + 0x0804),
			ioread32(g_hw.dmt_base + 0x0808),
			ioread32(g_hw.dmt_base + 0x0868),
			ioread32(g_hw.dmt_base + 0x0870),
			ioread32(g_hw.dmt_base + 0x08c0),
			ioread32(g_hw.dmt_base + 0x08c4));
		return count;
	}
	if (sysfs_streq(kbuf, "rxfltr_ghs_apply")) {
		u32 cb = ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_CLIP_CNT);
		u32 ob = ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_OVFL_CNT);

		rc = ecnt_vdsl_hw_apply_rxfltr_ghs_19(&g_hw, 0x1000U);
		msleep(50);
		pr_info("econet_dmt_open: RXFLTR_GHS19 rc=%d clip=%08x->%08x ovfl=%08x->%08x agcpwr=%08x teqmax=%08x\n",
			rc, cb, ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_CLIP_CNT),
			ob, ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_OVFL_CNT),
			ioread32(g_hw.dmt_base + ECNT_DMT_AGC_RX_PWR),
			ioread32(g_hw.dmt_base + ECNT_DMT_TEQ_OUT_MAX_VAL));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "afe_mode_bits")) {
		rc = ecnt_vdsl_hw_apply_afe_mode_bits(&g_hw);
		msleep(30);
		pr_info("econet_dmt_open: AFE_MODE_BITS rc=%d max_val=%08x 0804=%08x 0868=%08x 0870=%08x 08c0=%08x\n",
			rc, ioread32(g_hw.dmt_base + 0x0808),
			ioread32(g_hw.dmt_base + 0x0804),
			ioread32(g_hw.dmt_base + 0x0868),
			ioread32(g_hw.dmt_base + 0x0870),
			ioread32(g_hw.dmt_base + 0x08c0));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "diag_ram_win")) {
		static const struct {
			const char *name;
			u16 start;
			u16 end;
			u16 t0, t1, t2;
		} wins[] = {
			{ "A43-Lo", 36, 68, 40, 56, 64 },
			{ "A43-Hi", 68, 100, 72, 88, 96 },
			{ "B43-257", 252, 262, 256, 257, 258 },
			{ "B43-383", 378, 388, 382, 383, 384 },
			{ "B43-511", 504, 511, 509, 510, 511 },
		};
		size_t w;

		for (w = 0; w < ARRAY_SIZE(wins); w++) {
			u16 t, pk_t = wins[w].start;
			u32 pk_e = 0, e0 = 0, e1 = 0, e2 = 0, v = 0;

			for (t = wins[w].start; t <= wins[w].end; t++) {
				v = 0;
				ecnt_hal_diag_read_ram(&g_hw, t, &v);
				if (v > pk_e) {
					pk_e = v;
					pk_t = t;
				}
				if (t == wins[w].t0)
					e0 = v;
				if (t == wins[w].t1)
					e1 = v;
				if (t == wins[w].t2)
					e2 = v;
			}
			pr_info("econet_dmt_open: DIAG_WIN %s peak=#%u(0x%08x) | #%u=0x%08x #%u=0x%08x #%u=0x%08x\n",
				wins[w].name, pk_t, pk_e,
				wins[w].t0, e0, wins[w].t1, e1, wins[w].t2, e2);
		}
		return count;
	}
	if (sysfs_streq(kbuf, "tx_loopback_selftest")) {
		u32 qbuf[ECNT_GHS_CAPTURE_SAMPLES];
		u32 tbuf[ECNT_GHS_CAPTURE_SAMPLES];
		struct ecnt_ghs_tone_peak qtop[3], ttop[3];
		u64 qsum = 0, tsum = 0;
		size_t i;
		u8 sf_b, sf_a;

		ecnt_hal_set_loopback(&g_hw, true);
		ecnt_ghs_hw_init_rtones(&g_hw);
		msleep(150);
		ecnt_ghs_hw_capture_diag(&g_hw, qbuf, ECNT_GHS_CAPTURE_SAMPLES);
		ecnt_diag_find_top_tones(qbuf, ECNT_GHS_CAPTURE_SAMPLES, qtop);
		for (i = 0; i < ECNT_GHS_CAPTURE_SAMPLES; i++)
			qsum += qbuf[i];

		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		sf_b = ecnt_hal_symgen_free_state_size(&g_hw);
		for (i = 0; i < 6; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		sf_a = ecnt_hal_symgen_free_state_size(&g_hw);
		ecnt_ghs_hw_capture_diag(&g_hw, tbuf, ECNT_GHS_CAPTURE_SAMPLES);
		ecnt_diag_find_top_tones(tbuf, ECNT_GHS_CAPTURE_SAMPLES, ttop);
		for (i = 0; i < ECNT_GHS_CAPTURE_SAMPLES; i++)
			tsum += tbuf[i];
		ecnt_hal_set_loopback(&g_hw, false);

		pr_info("econet_dmt_open: TX_LPBK quiet_top=#%u(0x%08x) qsum=0x%llx | tx_top=#%u(0x%08x) tsum=0x%llx sf=%u->%u\n",
			qtop[0].idx, qtop[0].energy, (unsigned long long)qsum,
			ttop[0].idx, ttop[0].energy, (unsigned long long)tsum,
			sf_b, sf_a);
		return count;
	}
	if (sscanf(kbuf, "rx_gain %x", &val) == 1) {
		rc = ecnt_vdsl_hw_set_rx_gain(&g_hw, (u16)(val & 0xffffU));
		pr_info("econet_dmt_open: RX_GAIN set=0x%04x rc=%d\n",
			val & 0xffffU, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "rx_gain_sweep")) {
		static const u16 gains[] = { 0x0080, 0x0100, 0x0200, 0x0400, 0x0800, 0x1000 };
		size_t i, j;

		/* Sweepte DPSK RX acik kalsin ki gercek dpsk_nz olculsun */
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		for (i = 0; i < ARRAY_SIZE(gains); i++) {
			u32 ones = 0;

			ecnt_vdsl_hw_set_rx_gain(&g_hw, gains[i]); /* +SyncClrBit */
			msleep(60);
			for (j = 0; j < 16; j++) {
				if (ecnt_ghs_hw_read_dpsk(&g_hw) != 0)
					ones++;
				msleep(2);
			}
			pr_info("econet_dmt_open: SWEEP gain=0x%04x clip=0x%08x ovfl=0x%08x agcpwr=0x%08x teqmax=0x%08x feq4c=0x%08x dpsk_nz=%u/16\n",
				gains[i],
				ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_CLIP_CNT),
				ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_OVFL_CNT),
				ioread32(g_hw.dmt_base + ECNT_DMT_AGC_RX_PWR),
				ioread32(g_hw.dmt_base + ECNT_DMT_TEQ_OUT_MAX_VAL),
				ioread32(g_hw.dmt_base + 0x0a4c),
				ones);
		}
		return count;
	}
	if (sysfs_streq(kbuf, "afe_enable")) {
		rc = ecnt_afe_enable_datapath(&g_hw);
		pr_info("econet_dmt_open: AFE enable_datapath rc=%d\n", rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "fifo_test")) {
		struct ecnt_ghs_frame f = { .msg_type = GHS_MSG_CLR,
					    .revision = GHS_STD_ID_REVISION,
					    .caps = GHS_CAP_VDSL2 };
		u8 wire[32];
		size_t wlen = 0;
		u16 f0, f1, f2;

		rc = ecnt_ghs_encode_frame(&f, wire, sizeof(wire), &wlen);
		if (rc)
			return rc;
		ecnt_hal_symgen_flush_data_fifo(&g_hw);
		f0 = ecnt_hal_symgen_free_size(&g_hw);
		rc = ecnt_hal_symgen_write_fifo(&g_hw, wire, (u16)wlen);
		f1 = ecnt_hal_symgen_free_size(&g_hw);
		ecnt_hal_symgen_flush_data_fifo(&g_hw);
		f2 = ecnt_hal_symgen_free_size(&g_hw);
		pr_info("econet_dmt_open: FIFO_TEST len=%zu state_free=%u data_free: before=%u after_wr=%u after_flush=%u rc=%d\n",
			wlen, ecnt_hal_symgen_free_state_size(&g_hw), f0, f1, f2, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "diag_ram_dump")) {
		u16 i;

		for (i = 0; i < 8; i++) {
			rc = ecnt_hal_diag_read_ram(&g_hw, i, &val);
			pr_info("econet_dmt_open: DIAG_RAM[%u] = 0x%08x (rc=%d)\n",
				i, val, rc);
		}
		return count;
	}
	if (sscanf(kbuf, "int_mask %u", &val) == 1) {
		rc = ecnt_hal_set_int_mask_all(&g_hw, val != 0);
		pr_info("econet_dmt_open: int_mask(%u) rc=%d\n", val, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sscanf(kbuf, "clr_isr %x", &val) == 1) {
		rc = ecnt_hal_clear_isr(&g_hw, (u8)val);
		pr_info("econet_dmt_open: clr_isr(0x%02x) rc=%d\n", val & 0xff, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "dmt_clk_start")) {
		rc = ecnt_ghs_hw_start_dmt_clock(&g_hw);
		pr_info("econet_dmt_open: DMT_CLK_START rc=%d mode=0x%08x fft=0x%08x\n",
			rc, ioread32(g_hw.dmt_base + ECNT_DMT_SYS_MODE),
			ioread32(g_hw.dmt_base + ECNT_DMT_SYS_FFT));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_hw_init")) {
		rc = ecnt_ghs_hw_init_rtones(&g_hw);
		pr_info("econet_dmt_open: GHS_HW_INIT (B43=%u/%u/%u, diag=3, intp=3) rc=%d state_free=%u data_free=%u\n",
			ECNT_GHS_B43_TONE0, ECNT_GHS_B43_TONE1, ECNT_GHS_B43_TONE2,
			rc, ecnt_hal_symgen_free_state_size(&g_hw),
			ecnt_hal_symgen_free_size(&g_hw));
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_tx_clr")) {
		struct ecnt_ghs_frame f = { .msg_type = GHS_MSG_CLR,
					    .revision = GHS_STD_ID_REVISION,
					    .caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS };
		size_t wlen = 0;
		u16 fb = 0, fa = 0;
		u8 sf = 0;

		rc = ecnt_ghs_hw_tx_frame(&g_hw, &f, &wlen, &fb, &fa, &sf);
		pr_info("econet_dmt_open: GHS_TX_CLR rc=%d len=%zu data_free=%u->%u state_free=%u\n",
			rc, wlen, fb, fa, sf);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_dpsk_rx_on")) {
		rc = ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		pr_info("econet_dmt_open: GHS_DPSK_RX_ON rc=%d\n", rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sscanf(kbuf, "loopback %u", &val) == 1) {
		rc = ecnt_hal_set_loopback(&g_hw, val != 0);
		pr_info("econet_dmt_open: LOOPBACK(%u) rc=%d\n", val != 0, rc);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "abist_read")) {
		ecnt_hal_abist_read_report(&g_hw, &g_last_abist);
		pr_info("econet_dmt_open: ABIST_READ sts=0x%02x rpt=(0x%08x,0x%08x,0x%08x)\n",
			g_last_abist.status, g_last_abist.rpt0,
			g_last_abist.rpt1, g_last_abist.rpt2);
		return count;
	}
	if (sysfs_streq(kbuf, "abist_run")) {
		rc = ecnt_hal_set_loopback(&g_hw, true);
		if (!rc)
			rc = ecnt_hal_abist_enable(&g_hw, true);
		if (!rc) {
			msleep(250);
			ecnt_hal_abist_read_report(&g_hw, &g_last_abist);
			ecnt_hal_abist_enable(&g_hw, false);
		}
		pr_info("econet_dmt_open: ABIST_RUN rc=%d sts=0x%02x rpt=(0x%08x,0x%08x,0x%08x)\n",
			rc, g_last_abist.status, g_last_abist.rpt0,
			g_last_abist.rpt1, g_last_abist.rpt2);
		return rc ? rc : (ssize_t)count;
	}
	if (sscanf(kbuf, "sim_event %u", &val) == 1) {
		ecnt_compat_notify_event((int)val, 0);
		return count;
	}
	if (sysfs_streq(kbuf, "afe_write_test")) {
		u32 orig = 0, back = 0;
		int r1, r2, r3;

		/* Guvenli idempotent test: 0x04 oku -> ayni degeri geri yaz -> tekrar oku */
		r1 = ecnt_hal_afe_ext_read(&g_hw, 0x04, &orig);
		r2 = r1 ? r1 : ecnt_afe_ext_write(&g_hw, 0x04, orig);
		r3 = r2 ? r2 : ecnt_hal_afe_ext_read(&g_hw, 0x04, &back);
		pr_info("econet_dmt_open: AFE_WRITE_TEST reg=0x04 orig=0x%x back=0x%x rc=(%d,%d,%d)\n",
			orig, back, r1, r2, r3);
		return (r1 || r2 || r3) ? -EIO : (ssize_t)count;
	}
	if (sscanf(kbuf, "pll_fmt %u", &val) == 1) {
		g_ghs_pll_fmt = (u8)(val & 0xffU);
		pr_info("econet_dmt_open: GHS_PLL_FMT=%u\n", g_ghs_pll_fmt);
		return count;
	}
	if (sscanf(kbuf, "dnsamp_bypass %u", &val) == 1) {
		iowrite8(val ? 1U : 0U, g_hw.dmt_base + 0x08c0);
		pr_info("econet_dmt_open: DNSAMP_BYPASS=%u (0x08c0=%08x)\n",
			val ? 1U : 0U, ioread32(g_hw.dmt_base + 0x08c0));
		return count;
	}
	if (sscanf(kbuf, "ghs_qam_pwr_test %x", &val) == 1) {
		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, ECNT_GHS_A43_TONE0,
						 ECNT_GHS_A43_TONE1,
						 ECNT_GHS_A43_TONE2, (u16)(val & 0x0fffU));
		pr_info("econet_dmt_open: GHS_QAM_PWR_TEST pwr=0x%03x q72=%08x q88=%08x q96=%08x\n",
			val & 0x0fffU,
			ioread32(g_hw.dmt_base + 0xc000 + 72 * 4),
			ioread32(g_hw.dmt_base + 0xc000 + 88 * 4),
			ioread32(g_hw.dmt_base + 0xc000 + 96 * 4));
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_fft_steal")) {
		/* GhsHwFFTIFFTReset: HwFFTSetBitSteal(15024=0x3ab0), HwIfftBitStealing(10922=0x2aaa) */
		u16 f = 15024U, t = 10922U;

		iowrite8(f & 3U, g_hw.dmt_base + 0x0583);
		iowrite8((f >> 2) & 3U, g_hw.dmt_base + 0x0582);
		iowrite8((f >> 4) & 3U, g_hw.dmt_base + 0x0581);
		iowrite8((f >> 6) & 3U, g_hw.dmt_base + 0x0580);
		iowrite8((f >> 8) & 3U, g_hw.dmt_base + 0x0587);
		iowrite8((f >> 10) & 3U, g_hw.dmt_base + 0x0586);
		iowrite8((f >> 12) & 3U, g_hw.dmt_base + 0x0585);
		iowrite8(t & 3U, g_hw.dmt_base + 0x05c3);
		iowrite8((t >> 2) & 3U, g_hw.dmt_base + 0x05c2);
		iowrite8((t >> 4) & 3U, g_hw.dmt_base + 0x05c1);
		iowrite8((t >> 6) & 3U, g_hw.dmt_base + 0x05c0);
		iowrite8((t >> 8) & 3U, g_hw.dmt_base + 0x05c7);
		iowrite8((t >> 10) & 3U, g_hw.dmt_base + 0x05c6);
		iowrite8((t >> 12) & 3U, g_hw.dmt_base + 0x05c5);
		pr_info("econet_dmt_open: GHS_FFT_STEAL fft=%08x/%08x ifft=%08x/%08x\n",
			ioread32(g_hw.dmt_base + 0x0580), ioread32(g_hw.dmt_base + 0x0584),
			ioread32(g_hw.dmt_base + 0x05c0), ioread32(g_hw.dmt_base + 0x05c4));
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_quiet_only_a43")) {
		/* M17.2 kontrol: Hic R-TONES-REQ gondermeden saf QUIET + DPSK RX */
		ecnt_ghs_hw_init_tones(&g_hw, ECNT_GHS_A43_TONE0,
				       ECNT_GHS_A43_TONE1, ECNT_GHS_A43_TONE2);
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: GHS_QUIET_ONLY_A43 armed (TX YOK)\n");
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_req_a43_noqam")) {
		size_t i;

		/* M16.2-A birebir (TX_QAM/TX_BAND/PLL dokunulmadan!) */
		ecnt_ghs_hw_init_tones(&g_hw, ECNT_GHS_A43_TONE0,
				       ECNT_GHS_A43_TONE1, ECNT_GHS_A43_TONE2);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_ghs_hw_set_tx_gain(&g_hw, ECNT_DMT_TXFLTR_GAIN_RTONES);
		for (i = 0; i < 6; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		ecnt_hal_symgen_clr_fifo(&g_hw);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: GHS_REQ_A43_NOQAM armed\n");
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_clean_reset")) {
		/*
		 * M16.8: GhsHwDmtSysReset + GhsHwTeqReset birebir G.994.1 ayarlari!
		 * Onceden vdsl_17a_apply ile CP=320/544, CE=256/640, US1/US2 ve TEQ acik kaliyordu!
		 */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0028); /* TxCpCs = (0,0) */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x002c); /* RxCpCe = (0,0) */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0e00); /* US1 temizle */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0e04); /* US2 temizle */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0e80); /* DS1 temizle */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0e84); /* DS2 temizle */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0e88); /* DS3 temizle */
		iowrite8(0U, g_hw.dmt_base + 0x001b); /* TxIfft = 0 (VDSL G.994.1) veya 2 */
		iowrite8(7U, g_hw.dmt_base + 0x0015); /* TxIdft = 7 (HwSysSetTxIdftPoint) */
		iowrite8(4U, g_hw.dmt_base + 0x001a); /* RxIdft = 4 (GhsHwDmtSysReset!) */
		iowrite8(2U, g_hw.dmt_base + 0x0019); /* RxFft = 2 */
		iowrite8(3U, g_hw.dmt_base + 0x0017); /* xDSLMode = 3 */
		/* HwTeqBypass(): 0x0901..0x0903 = 0 */
		iowrite8(0U, g_hw.dmt_base + 0x0901);
		iowrite8(0U, g_hw.dmt_base + 0x0902);
		iowrite8(0U, g_hw.dmt_base + 0x0903);
		/* HwRxWindowActive(0) + Tx/RxWindow sıfır */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0780);
		iowrite32(0x00000000U, g_hw.dmt_base + 0x07a0);
		/* HwTxFltrAllPass(0) + UpSample(0) + SetPwrGain(0x00800000) + DoutScale(0) */
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite8(0U, g_hw.dmt_base + 0x0881);
		iowrite8(0U, g_hw.dmt_base + 0x0882);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		pr_info("econet_dmt_open: GHS_CLEAN_RESET cp0=%08x cp1=%08x mode=%08x fft=%08x teq0=%08x win=%08x\n",
			ioread32(g_hw.dmt_base + 0x0028),
			ioread32(g_hw.dmt_base + 0x002c),
			ioread32(g_hw.dmt_base + 0x0014),
			ioread32(g_hw.dmt_base + 0x0018),
			ioread32(g_hw.dmt_base + 0x0900),
			ioread32(g_hw.dmt_base + 0x0780));
		return count;
	}
	if (sysfs_streq(kbuf, "ro_snap_apply")) {
		/* M16.7: ro-snap v3 canli stok Showtime'dan cikan eksik bloklar */
		iowrite32(0x008000e0U, g_hw.dmt_base + 0x0024);
		/* QAM kontrol & olcek (0x0404/0x0428 RO silindi; sb/sh yardimcilari) */
		ecnt_vdsl_hw_write_qam_cfg(&g_hw, 0x0000U, 0x157eU);
		ecnt_vdsl_hw_write_qam_gain_ctrl(&g_hw, 1U, 0U, 0U);
		ecnt_vdsl_hw_write_qam_tcm(&g_hw, 1U, 0x0000U);
		iowrite32(0x0016a09eU, g_hw.dmt_base + 0x0420);
		/* SymGen yapilandirma (0x0518..0x0520) */
		iowrite32(0x01000400U, g_hw.dmt_base + 0x0518);
		iowrite32(0x00000500U, g_hw.dmt_base + 0x051c);
		iowrite32(0x0000000bU, g_hw.dmt_base + 0x0520);
		/* AFE_PATH_EN stok degeri */
		iowrite32(0x00000100U, g_hw.dmt_base + 0x080c);
		/* DIAG cift A43-Hi (72/88/96) + A43-Lo (40/56/64) + kontrol bitleri */
		iowrite32(0x01000000U, g_hw.dmt_base + 0x0c40);
		iowrite32(0x00010100U, g_hw.dmt_base + 0x0c44);
		iowrite32(0x00580048U, g_hw.dmt_base + 0x0c48);
		iowrite32(0x00000060U, g_hw.dmt_base + 0x0c4c);
		iowrite32(0x00380028U, g_hw.dmt_base + 0x0c50);
		iowrite32(0x00000040U, g_hw.dmt_base + 0x0c54);
		pr_info("econet_dmt_open: RO_SNAP_APPLY qam28=%08x qam04=%08x d40=%08x d44=%08x d48=%08x d50=%08x\n",
			ioread32(g_hw.dmt_base + 0x0428),
			ioread32(g_hw.dmt_base + 0x0404),
			ioread32(g_hw.dmt_base + 0x0c40),
			ioread32(g_hw.dmt_base + 0x0c44),
			ioread32(g_hw.dmt_base + 0x0c48),
			ioread32(g_hw.dmt_base + 0x0c50));
		return count;
	}
	if (sysfs_streq(kbuf, "txfltr_dump")) {
		u32 c[8];
		u8 i;

		for (i = 0; i < 8U; i++) {
			iowrite8(i, g_hw.dmt_base + 0x088f);
			c[i] = ioread32(g_hw.dmt_base + 0x0890);
		}
		pr_info("econet_dmt_open: TXFLTR_DUMP ctrl=%08x clip=%08x gain=%08x max=%08x pwr=%08x ovfl=%08x c0..3=%08x %08x %08x %08x c4..7=%08x %08x %08x %08x\n",
			ioread32(g_hw.dmt_base + 0x0880),
			ioread32(g_hw.dmt_base + 0x0884),
			ioread32(g_hw.dmt_base + 0x0888),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x0898),
			ioread32(g_hw.dmt_base + 0x089c),
			c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
		pr_info("econet_dmt_open: AFE_DUMP 0800=%08x 0804=%08x max=%08x 080c=%08x 0810=%08x 0868=%08x 0870=%08x slot2=%08x slot5=%08x\n",
			ioread32(g_hw.dmt_base + 0x0800),
			ioread32(g_hw.dmt_base + 0x0804),
			ioread32(g_hw.dmt_base + 0x0808),
			ioread32(g_hw.dmt_base + 0x080c),
			ioread32(g_hw.dmt_base + 0x0810),
			ioread32(g_hw.dmt_base + 0x0868),
			ioread32(g_hw.dmt_base + 0x0870),
			ioread32(g_hw.dmt_base + 0x1420),
			ioread32(g_hw.dmt_base + 0x1450));
		return count;
	}
	if (sysfs_streq(kbuf, "tx_stage_dump")) {
		pr_info("econet_dmt_open: TX_STAGE sys14=%08x sys18=%08x sys1c=%08x sys24=%08x sys28=%08x sys2c=%08x | qam00=%08x qam08=%08x qam10=%08x qam20=%08x qam28=%08x | sym00=%08x sym04=%08x sym18=%08x | ifft_max=%08x txw_max=%08x txf_max=%08x afe_max=%08x\n",
			ioread32(g_hw.dmt_base + 0x0014),
			ioread32(g_hw.dmt_base + 0x0018),
			ioread32(g_hw.dmt_base + 0x001c),
			ioread32(g_hw.dmt_base + 0x0024),
			ioread32(g_hw.dmt_base + 0x0028),
			ioread32(g_hw.dmt_base + 0x002c),
			ioread32(g_hw.dmt_base + 0x0400),
			ioread32(g_hw.dmt_base + 0x0408),
			ioread32(g_hw.dmt_base + 0x0410),
			ioread32(g_hw.dmt_base + 0x0420),
			ioread32(g_hw.dmt_base + 0x0428),
			ioread32(g_hw.dmt_base + 0x0500),
			ioread32(g_hw.dmt_base + 0x0504),
			ioread32(g_hw.dmt_base + 0x0518),
			ioread32(g_hw.dmt_base + 0x05dc),
			ioread32(g_hw.dmt_base + 0x0788),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x0808));
		pr_info("econet_dmt_open: TX_STAGE2 tb15=%08x tb0=%08x tbt0=%08x tbt14=%04x | rb15=%08x rb0=%08x rbt0=%04x | qam_wt=%08x/%08x ifft_ctl=%08x/%08x txw_ctl=%08x/%08x dsym=%08x\n",
			ioread32(g_hw.dmt_base + 0x0e3c),
			ioread32(g_hw.dmt_base + 0x0e00),
			ioread32(g_hw.dmt_base + 0x0e44),
			ioread16(g_hw.dmt_base + 0x0e7e),
			ioread32(g_hw.dmt_base + 0x0ebc),
			ioread32(g_hw.dmt_base + 0x0e80),
			ioread16(g_hw.dmt_base + 0x0ec6),
			ioread32(g_hw.dmt_base + 0x0430),
			ioread32(g_hw.dmt_base + 0x043c),
			ioread32(g_hw.dmt_base + 0x05c0),
			ioread32(g_hw.dmt_base + 0x05d8),
			ioread32(g_hw.dmt_base + 0x0780),
			ioread32(g_hw.dmt_base + 0x0794),
			ioread32(g_hw.dmt_base + 0x0c34));
		return count;
	}
	if (sysfs_streq(kbuf, "tx_probe")) {
		/* M19.3: F2 (txo=0) uzerinde clipping'siz tam guc (stok seviyesi afe=0x5000..0x7500) noktasi */
		static const u32 gains[4] = { 0x00020000U, 0x00040000U, 0x00060000U, 0x000e39f5U };
		static const u16 pwrs[2]  = { 0x0080U, 0x0180U };
		int pi, gi;

		for (pi = 0; pi < 2; pi++) {
			for (gi = 0; gi < 4; gi++) {
				u32 txfm, txc, txo, afem;
				size_t i;

				ecnt_ghs_hw_init_tx_qam_and_band(&g_hw,
								 ECNT_GHS_A43_TONE0,
								 ECNT_GHS_A43_TONE1,
								 ECNT_GHS_A43_TONE2,
								 pwrs[pi]);
				ecnt_ghs_hw_init_tones(&g_hw,
						       ECNT_GHS_A43_TONE0,
						       ECNT_GHS_A43_TONE1,
						       ECNT_GHS_A43_TONE2);
				ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
				ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
				iowrite32(gains[gi], g_hw.dmt_base + 0x0888);
				iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
				ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
				ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
				for (i = 0; i < 6; i++) {
					if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
						ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
					msleep(25);
				}
				txfm = ioread32(g_hw.dmt_base + 0x0894);
				txc  = ioread32(g_hw.dmt_base + 0x0884);
				txo  = ioread32(g_hw.dmt_base + 0x089c);
				afem = ioread32(g_hw.dmt_base + 0x0808);
				pr_info("econet_dmt_open: LIN pwr=%04x gain=%08x | txf=%08x txc=%08x txo=%08x afe=%08x\n",
					pwrs[pi], gains[gi], txfm, txc, txo, afem);
			}
		}
		return count;
	}
	if (sscanf(kbuf, "m20_rtones %u %x %x %u", &val, &g_last_afe_addr, &g_last_afe_val, &val2) == 4) {
		/*
		 * M20.0: GERCEK G.994.1 (GhsTxTabSetInit) R-TONES-REQ UPSTREAM TONLARI!
		 *   set 0: A43+B43+V43 (9,17,25, 37,45,53, 944,972,999)
		 *   set 1: A43         (9,17,25)
		 *   set 2: B43         (37,45,53)
		 *   set 3: V43         (944,972,999)
		 *   set 4: A43+B43     (9,17,25, 37,45,53)
		 * pwr_hex:  TX_QAM gucu (V43 icin pwr/6)
		 * gain_hex: TXFLTR 0x0888 kazanci (0x00040000 lineer!)
		 * val2:     R-TONES-REQ suresi (ms, ornek 2500)
		 */
		u16 pwr = (u16)(g_last_afe_addr & 0x0fffU);
		u16 vpwr = (u16)((pwr > 6U) ? (pwr / 6U) : pwr);
		u32 gain = g_last_afe_val;
		u32 req_ms = val2 ? val2 : 1500U;
		u32 s0, s4, txfm, txc, txo, afem;
		u16 i;
		size_t n_it, k;

		/* Onceki kuyrugu bosalt */
		ecnt_ghs_hw_tx_quiet(&g_hw, 100U);
		msleep(40);

		/* TX_BAND[0]=0..1023, RX_BAND[0]=0..511 */
		iowrite16(0U, g_hw.dmt_base + 0x0e02);
		iowrite16(1023U, g_hw.dmt_base + 0x0e00);
		iowrite16(1024U, g_hw.dmt_base + 0x0e46);
		iowrite16(1024U, g_hw.dmt_base + 0x001e);
		iowrite16(0U, g_hw.dmt_base + 0x0e82);
		iowrite16(511U, g_hw.dmt_base + 0x0e80);
		iowrite16(512U, g_hw.dmt_base + 0x0ec6);
		iowrite16(512U, g_hw.dmt_base + 0x001c);
		iowrite8(1U, g_hw.dmt_base + 0x0023);

		/* HwQamTxTblWrite: sadece gercek G.994.1 US tonlarini yukle */
		for (i = 0; i < 1024U; i++) {
			u32 g = 0U;

			if ((val == 0U || val == 1U || val == 4U) &&
			    (i == 9U || i == 17U || i == 25U))
				g = ((u32)pwr << 16);
			if ((val == 0U || val == 2U || val == 4U) &&
			    (i == 37U || i == 45U || i == 53U))
				g = ((u32)pwr << 16);
			if ((val == 0U || val == 3U) &&
			    (i == 944U || i == 972U || i == 999U))
				g = ((u32)vpwr << 16);
			iowrite32(g | (i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
		}

		/* RX C-TONES dedektor konfigurasyonu (stok showtime: 72/88/96 ve 40/56/64) */
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);

		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(gain, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);

		/* R-TONES-REQ surekli besle */
		n_it = req_ms / 25U;
		if (n_it < 10U)
			n_it = 10U;
		if (n_it > 200U)
			n_it = 200U;
		for (k = 0; k < n_it; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		s0 = ioread32(g_hw.dmt_base + 0x0500);
		s4 = ioread32(g_hw.dmt_base + 0x0504);
		txfm = ioread32(g_hw.dmt_base + 0x0894);
		txc  = ioread32(g_hw.dmt_base + 0x0884);
		txo  = ioread32(g_hw.dmt_base + 0x089c);
		afem = ioread32(g_hw.dmt_base + 0x0808);

		/* Sessizlige gec ve IRQ19 DPSK RX dinle */
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000U);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M20_RTONES set=%u pwr=%04x vpwr=%04x gain=%08x ms=%u s0=%08x s4=%08x | txf=%08x txc=%08x txo=%08x afe=%08x\n",
			val, pwr, vpwr, gain, req_ms, s0, s4, txfm, txc, txo, afem);
		return count;
	}
	if (sscanf(kbuf, "m20_tx_verify %u %x %x", &val, &g_last_afe_addr, &g_last_afe_val) == 3) {
		/*
		 * M20.1: Loopback veya canli hatta TX_QAM (0xc000) -> IFFT -> TXW -> TXF -> AFE -> DIAG_RAM dogrulamasi
		 *   val:      0=B43(37,45,53), 1=A43(9,17,25), 2=ZERO(hic ton yok!)
		 *   pwr_hex:  TX_QAM gucu (0x0000..0x0fff)
		 *   gain_hex: TXFLTR 0x0888 kazanci
		 */
		u16 pwr = (u16)(g_last_afe_addr & 0x0fffU);
		u32 gain = g_last_afe_val;
		u16 i, idxs[10] = { 9, 17, 25, 37, 45, 53, 40, 56, 72, 257 };
		u32 dv[10];
		u32 ifftm, txwm, txfm, txc, txo, afem;
		size_t k;

		ecnt_ghs_hw_tx_quiet(&g_hw, 100U);
		msleep(40);

		iowrite16(0U, g_hw.dmt_base + 0x0e02);
		iowrite16(1023U, g_hw.dmt_base + 0x0e00);
		iowrite16(1024U, g_hw.dmt_base + 0x0e46);
		iowrite16(1024U, g_hw.dmt_base + 0x001e);
		iowrite16(0U, g_hw.dmt_base + 0x0e82);
		iowrite16(511U, g_hw.dmt_base + 0x0e80);
		iowrite16(512U, g_hw.dmt_base + 0x0ec6);
		iowrite16(512U, g_hw.dmt_base + 0x001c);
		iowrite8(1U, g_hw.dmt_base + 0x0023);

		for (i = 0; i < 1024U; i++) {
			u32 g = 0U;

			if (val == 0U && (i == 37U || i == 45U || i == 53U))
				g = ((u32)pwr << 16);
			if (val == 1U && (i == 9U || i == 17U || i == 25U))
				g = ((u32)pwr << 16);
			iowrite32(g | (i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
		}

		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(gain, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		/* Peak latch temizle: IFFT/TXW/TXF/RX */
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);

		/* 400ms R-TONES-REQ */
		for (k = 0; k < 16U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		ifftm = ioread32(g_hw.dmt_base + 0x05dc);
		txwm  = ioread32(g_hw.dmt_base + 0x0788);
		txfm  = ioread32(g_hw.dmt_base + 0x0894);
		txc   = ioread32(g_hw.dmt_base + 0x0884);
		txo   = ioread32(g_hw.dmt_base + 0x089c);
		afem  = ioread32(g_hw.dmt_base + 0x0808);

		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);
		msleep(80);
		for (k = 0; k < 10U; k++) {
			dv[k] = 0;
			ecnt_hal_diag_read_ram(&g_hw, idxs[k], &dv[k]);
		}
		pr_info("econet_dmt_open: M20_1 set=%u pwr=%04x gain=%08x | qam37=%08x qam9=%08x | ifft=%08x txw=%08x txf=%08x txc=%02x txo=%08x afe=%08x\n",
			val, pwr, gain,
			ioread32(g_hw.dmt_base + 0xc000U + 37U * 4U),
			ioread32(g_hw.dmt_base + 0xc000U + 9U * 4U),
			ifftm, txwm, txfm, txc & 0xff, txo, afem);
		pr_info("econet_dmt_open: M20_1_DR 9=%x 17=%x 25=%x | 37=%x 45=%x 53=%x | 40=%x 56=%x 72=%x 257=%x\n",
			dv[0], dv[1], dv[2], dv[3], dv[4], dv[5], dv[6], dv[7], dv[8], dv[9]);
		return count;
	}
	if (sysfs_streq(kbuf, "m20_2_qam_probe")) {
		/*
		 * M20.2: HwQamReadTable + HwQamSetIfftInWatchTone(37, 100) + IFFT giriş I/Q gozlemi
		 * Amac: TX_QAM (0xc000) gercekten IFFT girisine gidiyor mu?
		 */
		u32 cases[4][2] = {
			{ 0x0000U, 0U }, /* ZERO: gain=0, bits=0 */
			{ 0x0180U, 0U }, /* B43 tone 37: gain=0x180, bits=0 */
			{ 0x0180U, 2U }, /* B43 tone 37: gain=0x180, bits=2 */
			{ 0x0180U, 0U }, /* B43 tone 37 + mode1/DpskSym test */
		};
		size_t c, k;
		u16 i;

		for (c = 0; c < 4; c++) {
			u32 qam_rb = 0, w1 = 0, w2 = 0, d38 = 0, d3c = 0;
			u32 ifftm, txwm, txfm, txc, afem;
			u32 pwr = cases[c][0], bits = cases[c][1];
			u8 qpage;

			ecnt_ghs_hw_tx_quiet(&g_hw, 60U);
			msleep(30);

			/* Band0 = 0..1023 */
			iowrite16(0U, g_hw.dmt_base + 0x0e02);
			iowrite16(1023U, g_hw.dmt_base + 0x0e00);
			iowrite16(1024U, g_hw.dmt_base + 0x0e46);
			iowrite16(1024U, g_hw.dmt_base + 0x001e);

			for (i = 0; i < 1024U; i++) {
				u32 v = (i & 0x0fffU);

				if (i == 37U || i == 45U || i == 53U)
					v = (pwr << 16) | ((bits & 0xfU) << 12) | i;
				iowrite32(v, g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
			}

			/* HwQamReadTable(37) */
			iowrite16(37U, g_hw.dmt_base + 0x0426);
			iowrite8(1U, g_hw.dmt_base + 0x0425);
			for (k = 0; k < 100; k++) {
				qam_rb = ioread32(g_hw.dmt_base + 0x0428);
				if (qam_rb & 0x80000000U)
					break;
			}

			/* HwQamSetIfftInWatchTone(37, 100) */
			iowrite16(37U, g_hw.dmt_base + 0x042e);
			iowrite16(100U, g_hw.dmt_base + 0x042c);

			ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
			iowrite8(0U, g_hw.dmt_base + 0x0880);
			iowrite32(0x00040000U, g_hw.dmt_base + 0x0888);
			iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);

			/* C=3'te HwSymGenDpskSym(1) (0x00800049) dene; digerlerinde ToneReq (0x40801149) */
			for (k = 0; k < 16U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0) {
					if (c == 3)
						iowrite32(0x00800049U, g_hw.dmt_base + 0x0500);
					else
						ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
				}
				msleep(20);
			}
			w1 = ioread32(g_hw.dmt_base + 0x0430);
			w2 = ioread32(g_hw.dmt_base + 0x0434);
			d38 = ioread32(g_hw.dmt_base + 0x0438);
			d3c = ioread32(g_hw.dmt_base + 0x043c);
			qpage = ioread8(g_hw.dmt_base + 0x0407);
			ifftm = ioread32(g_hw.dmt_base + 0x05dc);
			txwm  = ioread32(g_hw.dmt_base + 0x0788);
			txfm  = ioread32(g_hw.dmt_base + 0x0894);
			txc   = ioread32(g_hw.dmt_base + 0x0884);
			afem  = ioread32(g_hw.dmt_base + 0x0808);
			pr_info("econet_dmt_open: M20_2 c=%zu pwr=%04x b=%u qpg=%u qrb=%08x | w37=%08x w100=%08x d38=%08x d3c=%08x | ifft=%08x txw=%08x txf=%08x txc=%02x afe=%08x\n",
				c, pwr, bits, qpage, qam_rb, w1, w2, d38, d3c,
				ifftm, txwm, txfm, txc & 0xff, afem);
		}
		/* Ek test: 0x0420 (RMS_4QAM_PWR) degistirmek txf'yi degistiriyor mu? */
		iowrite32(0x00010000U, g_hw.dmt_base + 0x0420);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		for (k = 0; k < 16U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(20);
		}
		pr_info("econet_dmt_open: M20_2_RMS4=00010000 | w37=%08x w100=%08x | ifft=%08x txw=%08x txf=%08x afe=%08x\n",
			ioread32(g_hw.dmt_base + 0x0430),
			ioread32(g_hw.dmt_base + 0x0434),
			ioread32(g_hw.dmt_base + 0x05dc),
			ioread32(g_hw.dmt_base + 0x0788),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x0808));
		/* Ek test 2: 0x0518/0x0404/0x0420 sifirla, sadece HwQamSetRms4QamPwr=0 */
		iowrite32(0x00000000U, g_hw.dmt_base + 0x0420);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		for (k = 0; k < 16U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(20);
		}
		pr_info("econet_dmt_open: M20_2_RMS4=00000000 | w37=%08x w100=%08x | ifft=%08x txw=%08x txf=%08x afe=%08x\n",
			ioread32(g_hw.dmt_base + 0x0430),
			ioread32(g_hw.dmt_base + 0x0434),
			ioread32(g_hw.dmt_base + 0x05dc),
			ioread32(g_hw.dmt_base + 0x0788),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x0808));
		/* Ek test 3: IFFT scaling 0x0580..0x05cc = 0x00000000 vs 0x02020202? Sadece read! */
		pr_info("econet_dmt_open: M20_2_IFFT580=%08x %08x %08x %08x | 5c0=%08x %08x %08x %08x\n",
			ioread32(g_hw.dmt_base + 0x0580),
			ioread32(g_hw.dmt_base + 0x0584),
			ioread32(g_hw.dmt_base + 0x0588),
			ioread32(g_hw.dmt_base + 0x058c),
			ioread32(g_hw.dmt_base + 0x05c0),
			ioread32(g_hw.dmt_base + 0x05c4),
			ioread32(g_hw.dmt_base + 0x05c8),
			ioread32(g_hw.dmt_base + 0x05cc));
		return count;
	}
	if (sysfs_streq(kbuf, "m20_3_page_swap")) {
		/*
		 * M20.3: TX_QAM (0xc000) yaz -> page swap (0x01800040 / 0x41801149) ->
		 * HwQamReadTable(37) gercekten 0x81800025 mi?! + IFFT/TXW/TXF/AFE/DIAG!
		 */
		u32 qrb, w37, w100, ifftm, txwm, txfm, txc, afem;
		u16 i;
		size_t k;
		u8 qpg;

		/* 1) Band0 = 0..1023 + 0xc000 B43 (37/45/53, pwr=0x0180) yaz (2520 girdi!) */
		iowrite16(0U, g_hw.dmt_base + 0x0e02);
		iowrite16(1023U, g_hw.dmt_base + 0x0e00);
		iowrite16(1024U, g_hw.dmt_base + 0x0e46);
		iowrite16(1024U, g_hw.dmt_base + 0x001e);
		for (i = 0; i < 2520U; i++) {
			u32 v = (i & 0x0fffU);

			if (i == 37U || i == 45U || i == 53U)
				v = (0x0180U << 16) | i;
			iowrite32(v, g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
		}

		/* 2) Swap ONCESI ReadTable(37) ve ReadTable(0) */
		iowrite16(37U, g_hw.dmt_base + 0x0426);
		iowrite8(1U, g_hw.dmt_base + 0x0425);
		for (k = 0; k < 100; k++) {
			qrb = ioread32(g_hw.dmt_base + 0x0428);
			if (qrb & 0x80000000U)
				break;
		}
		pr_info("econet_dmt_open: M20_3 PRE  qpg=%u qrb37=%08x c000[37]=%08x\n",
			ioread8(g_hw.dmt_base + 0x0407), qrb,
			ioread32(g_hw.dmt_base + 0xc000U + 37U * 4U));

		/* 3) HwSymGenSignal(0, 1, 1, 1, 0...) -> 0x01c00040 + ToneReq(mode1=1 -> 0x41801149)! */
		iowrite32(0x01c00040U, g_hw.dmt_base + 0x0500);
		msleep(30);
		iowrite16(37U, g_hw.dmt_base + 0x042e);
		iowrite16(100U, g_hw.dmt_base + 0x042c);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x00040000U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);

		for (k = 0; k < 20U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, true); /* 0x41801149! */
			msleep(25);
		}
		iowrite16(37U, g_hw.dmt_base + 0x0426);
		iowrite8(1U, g_hw.dmt_base + 0x0425);
		for (k = 0; k < 100; k++) {
			qrb = ioread32(g_hw.dmt_base + 0x0428);
			if (qrb & 0x80000000U)
				break;
		}
		qpg = ioread8(g_hw.dmt_base + 0x0407);
		w37 = ioread32(g_hw.dmt_base + 0x0430);
		w100 = ioread32(g_hw.dmt_base + 0x0434);
		ifftm = ioread32(g_hw.dmt_base + 0x05dc);
		txwm = ioread32(g_hw.dmt_base + 0x0788);
		txfm = ioread32(g_hw.dmt_base + 0x0894);
		txc = ioread32(g_hw.dmt_base + 0x0884);
		afem = ioread32(g_hw.dmt_base + 0x0808);
		pr_info("econet_dmt_open: M20_3 POST_M1 qpg=%u qrb37=%08x w37=%08x w100=%08x | ifft=%08x txw=%08x txf=%08x txc=%02x afe=%08x\n",
			qpg, qrb, w37, w100, ifftm, txwm, txfm, txc & 0xff, afem);

		/* 4) Test ZERO (tum 0xc000 sifir!) + page swap geri (0x40801149!) */
		for (i = 0; i < 2520U; i++)
			iowrite32((i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
		iowrite32(0x00c00040U, g_hw.dmt_base + 0x0500);
		msleep(30);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		for (k = 0; k < 20U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false); /* 0x40801149! */
			msleep(25);
		}
		iowrite16(37U, g_hw.dmt_base + 0x0426);
		iowrite8(1U, g_hw.dmt_base + 0x0425);
		for (k = 0; k < 100; k++) {
			qrb = ioread32(g_hw.dmt_base + 0x0428);
			if (qrb & 0x80000000U)
				break;
		}
		pr_info("econet_dmt_open: M20_3 ZERO_M0 qpg=%u qrb37=%08x w37=%08x | ifft=%08x txw=%08x txf=%08x afe=%08x\n",
			ioread8(g_hw.dmt_base + 0x0407), qrb,
			ioread32(g_hw.dmt_base + 0x0430),
			ioread32(g_hw.dmt_base + 0x05dc),
			ioread32(g_hw.dmt_base + 0x0788),
			ioread32(g_hw.dmt_base + 0x0894),
			ioread32(g_hw.dmt_base + 0x0808));

		/* 5) HwQamReadTable(908=0x38c) vs ReadTable(0) vs ReadTable(37) */
		iowrite16(0U, g_hw.dmt_base + 0x0426);
		iowrite8(1U, g_hw.dmt_base + 0x0425);
		for (k = 0; k < 100; k++) {
			qrb = ioread32(g_hw.dmt_base + 0x0428);
			if (qrb & 0x80000000U)
				break;
		}
		pr_info("econet_dmt_open: M20_3 QRB0=%08x | qpg=%u sym00=%08x\n",
			qrb, ioread8(g_hw.dmt_base + 0x0407),
			ioread32(g_hw.dmt_base + 0x0500));
		return count;
	}
	if (sscanf(kbuf, "m20_4_real_ghs %u %x %x %u", &val, &g_last_afe_addr, &g_last_afe_val, &val2) == 4) {
		/*
		 * M20.4: GERCEK TX_QAM PAGE-SWAP + GERCEK G.994.1 UPSTREAM TONLARI + TAM GUC!
		 *   val:      0=A43+B43+V43, 1=A43(9/17/25), 2=B43(37/45/53), 3=A43+B43
		 *   pwr_hex:  orn. 0x0fff (stok GhsTxTabSetInit!)
		 *   gain_hex: orn. 0x000f11b2 (stok GhsHwFilterReset!)
		 *   val2:     sure (ms, orn. 2500)
		 */
		u16 pwr = (u16)(g_last_afe_addr & 0x0fffU);
		u16 vpwr = (u16)((pwr > 6U) ? (pwr / 6U) : pwr);
		u32 gain = g_last_afe_val;
		u32 req_ms = val2 ? val2 : 2500U;
		u32 qrb = 0, w_act = 0, w_zero = 0;
		u32 s0, s4, ifftm, txwm, txfm, txc, txo, afem;
		u16 i, watch_t;
		u8 cur_pg, nxt_pg;
		size_t k, n_it;

		/* Onceki kuyrugu bosalt */
		ecnt_ghs_hw_tx_quiet(&g_hw, 60U);
		msleep(30);

		/* TX_BAND[0]=0..1023, RX_BAND[0]=0..511 */
		iowrite16(0U, g_hw.dmt_base + 0x0e02);
		iowrite16(1023U, g_hw.dmt_base + 0x0e00);
		iowrite16(1024U, g_hw.dmt_base + 0x0e46);
		iowrite16(1024U, g_hw.dmt_base + 0x001e);
		iowrite16(0U, g_hw.dmt_base + 0x0e82);
		iowrite16(511U, g_hw.dmt_base + 0x0e80);
		iowrite16(512U, g_hw.dmt_base + 0x0ec6);
		iowrite16(512U, g_hw.dmt_base + 0x001c);
		iowrite8(1U, g_hw.dmt_base + 0x0023);

		/* HwQamTxTblWrite: 2520 giris (shadow page) */
		for (i = 0; i < 2520U; i++) {
			u32 g = 0U;

			if ((val == 0U || val == 1U || val == 3U) &&
			    (i == 9U || i == 17U || i == 25U))
				g = ((u32)pwr << 16);
			if ((val == 0U || val == 2U || val == 3U) &&
			    (i == 37U || i == 45U || i == 53U))
				g = ((u32)pwr << 16);
			if (val == 0U && (i == 944U || i == 972U || i == 999U))
				g = ((u32)vpwr << 16);
			iowrite32(g | (i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
		}

		/* Aktif sayfanin TERSINE gecis (bit 24 = nxt_pg!) */
		cur_pg = ioread8(g_hw.dmt_base + 0x0407) & 1U;
		nxt_pg = cur_pg ? 0U : 1U;
		iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), g_hw.dmt_base + 0x0500);
		msleep(30);

		watch_t = (val == 1U) ? 9U : 37U;
		iowrite16(watch_t, g_hw.dmt_base + 0x042e);
		iowrite16(100U, g_hw.dmt_base + 0x042c);

		/* RX C-TONES dedektor (stok: 72/88/96 ve 40/56/64) */
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);

		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(gain, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);

		/* R-TONES-REQ (nxt_pg -> 0x41801149 veya 0x40801149!) */
		n_it = req_ms / 25U;
		if (n_it < 10U)
			n_it = 10U;
		if (n_it > 200U)
			n_it = 200U;
		for (k = 0; k < n_it; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(25);
		}
		iowrite16(watch_t, g_hw.dmt_base + 0x0426);
		iowrite8(1U, g_hw.dmt_base + 0x0425);
		for (k = 0; k < 100; k++) {
			qrb = ioread32(g_hw.dmt_base + 0x0428);
			if (qrb & 0x80000000U)
				break;
		}
		w_act = ioread32(g_hw.dmt_base + 0x0430);
		w_zero = ioread32(g_hw.dmt_base + 0x0434);
		s0 = ioread32(g_hw.dmt_base + 0x0500);
		s4 = ioread32(g_hw.dmt_base + 0x0504);
		ifftm = ioread32(g_hw.dmt_base + 0x05dc);
		txwm = ioread32(g_hw.dmt_base + 0x0788);
		txfm = ioread32(g_hw.dmt_base + 0x0894);
		txc = ioread32(g_hw.dmt_base + 0x0884);
		txo = ioread32(g_hw.dmt_base + 0x089c);
		afem = ioread32(g_hw.dmt_base + 0x0808);

		/* QUIET + IRQ19 DPSK dinle (ayni nxt_pg ile!) */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (1000U << 6), g_hw.dmt_base + 0x0500);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, (val == 1U) ? 64U : 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M20_4 set=%u pwr=%04x gain=%08x pg=%u->%u(now=%u) qrb%u=%08x w=%08x/%08x | s0=%08x ifft=%08x txw=%08x txf=%08x txc=%02x txo=%08x afe=%08x\n",
			val, pwr, gain, cur_pg, nxt_pg, ioread8(g_hw.dmt_base + 0x0407),
			watch_t, qrb, w_act, w_zero, s0, ifftm, txwm, txfm,
			txc & 0xff, txo, afem);
		return count;
	}
	if (sysfs_streq(kbuf, "m20_5_echo")) {
		/*
		 * M20.5: CANLI HAT (LOOPBACK=0) TX HIBRIT YANKI (ECHO) TESTI!
		 * Amac: TX sinyali gercekten EN7556/hat surucusunden analog hibrite cikiyor mu?
		 *   Adim 1: TX=ZERO (sessiz) -> DIAG_RAM #9,#17,#25,#37,#45,#53 + RX_ADC_MAX
		 *   Adim 2: TX=B43 (37/45/53, pwr=0x0fff, gain=0x000f11b2) AKARKEN -> DIAG_RAM + RX_ADC_MAX
		 *   Adim 3: TX=A43 (9/17/25, pwr=0x0fff, gain=0x00080000) AKARKEN -> DIAG_RAM + RX_ADC_MAX
		 *   Adim 4: TX=B43 LOOPBACK=1 -> ayni tonlarin referans seviyesi!
		 */
		u16 idxs[8] = { 9, 17, 25, 37, 45, 53, 72, 257 };
		u32 dv[8];
		u16 i;
		size_t k;
		u8 cur_pg, nxt_pg;
		int step;

		for (step = 0; step < 4; step++) {
			u32 pwr = (step == 0) ? 0U : 0x0fffU;
			u32 gain = (step == 2) ? 0x00080000U : 0x000f11b2U;
			u32 txfm, txc, afem;

			ecnt_hal_set_loopback(&g_hw, step == 3);
			ecnt_ghs_hw_tx_quiet(&g_hw, 40U);
			msleep(30);

			iowrite16(0U, g_hw.dmt_base + 0x0e02);
			iowrite16(1023U, g_hw.dmt_base + 0x0e00);
			iowrite16(1024U, g_hw.dmt_base + 0x0e46);
			iowrite16(1024U, g_hw.dmt_base + 0x001e);
			iowrite16(0U, g_hw.dmt_base + 0x0e82);
			iowrite16(511U, g_hw.dmt_base + 0x0e80);
			iowrite16(512U, g_hw.dmt_base + 0x0ec6);
			iowrite16(512U, g_hw.dmt_base + 0x001c);
			iowrite8(1U, g_hw.dmt_base + 0x0023);

			for (i = 0; i < 2520U; i++) {
				u32 g = 0U;

				if ((step == 1 || step == 3) && (i == 37U || i == 45U || i == 53U))
					g = (pwr << 16);
				if (step == 2 && (i == 9U || i == 17U || i == 25U))
					g = (pwr << 16);
				iowrite32(g | (i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
			}

			cur_pg = ioread8(g_hw.dmt_base + 0x0407) & 1U;
			nxt_pg = cur_pg ? 0U : 1U;
			iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), g_hw.dmt_base + 0x0500);
			msleep(30);

			ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
			iowrite8(0U, g_hw.dmt_base + 0x0880);
			iowrite32(gain, g_hw.dmt_base + 0x0888);
			iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false); /* DIAG_MODE=3 */

			/* R-TONES-REQ AKARKEN olc! */
			for (k = 0; k < 20U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(25);
			}
			for (k = 0; k < 8U; k++)
				dv[k] = m21_diag_read_sync(&g_hw, idxs[k]);
			txfm = ioread32(g_hw.dmt_base + 0x0894);
			txc  = ioread32(g_hw.dmt_base + 0x0884);
			afem = ioread32(g_hw.dmt_base + 0x0808);
			pr_info("econet_dmt_open: M20_5 s=%d(%s) lpbk=%d pg=%u->%u txf=%08x txc=%02x afe=%08x | 9=%x 17=%x 25=%x | 37=%x 45=%x 53=%x | 72=%x 257=%x\n",
				step,
				step == 0 ? "ZERO" : (step == 1 ? "B43_LINE" : (step == 2 ? "A43_LINE" : "B43_LPBK")),
				step == 3, cur_pg, ioread8(g_hw.dmt_base + 0x0407),
				txfm, txc & 0xff, afem,
				dv[0], dv[1], dv[2], dv[3], dv[4], dv[5], dv[6], dv[7]);
		}
		ecnt_hal_set_loopback(&g_hw, false);
		return count;
	}
	if (sysfs_streq(kbuf, "m21_1_diag")) {
		static const u16 sweep_tones[] = { 17, 45, 96, 257, 972 };
		static const u16 t45 = 45U;
		struct m21_case {
			u8 sys_lpbk;
			bool afe_dig;
			u8 rx_idx;
			u8 dnsamp;
			const char *tag;
		};
		static const struct m21_case cases[] = {
			{ 1, false, 19, 0, "OLD_S1_RX19_D0" },
			{ 9, true,  19, 0, "LPBK9_AFEDIG_RX19_D0" },
			{ 9, true,  18, 0, "LPBK9_AFEDIG_RX18_D0" },
			{ 9, true,  18, 1, "LPBK9_AFEDIG_RX18_D1" },
			{ 9, true,  17, 0, "LPBK9_AFEDIG_RX17_D0" },
			{ 8, false, 18, 0, "LPBK8_NOAFE_RX18_D0" },
		};
		u32 r80c_pre, r80c_w100, r80c_w101, r80c_w100b, txfm, afem;
		u32 d17, d45, d96, d257, pk_e;
		u32 lp0, lp60, lp150, lp300, lp600, lp1500;
		u16 pk_t;
		size_t ci, k, ti;
		u8 nxt_pg;
		static const u16 pwrs[] = { 0x0040U, 0x0100U, 0x0400U, 0x0fffU };

		r80c_pre = ioread32(g_hw.dmt_base + 0x080c);
		iowrite32(0x00000100U, g_hw.dmt_base + 0x080c);
		udelay(20);
		r80c_w100 = ioread32(g_hw.dmt_base + 0x080c);
		iowrite32(0x00000101U, g_hw.dmt_base + 0x080c);
		udelay(20);
		r80c_w101 = ioread32(g_hw.dmt_base + 0x080c);
		iowrite32(0x00000100U, g_hw.dmt_base + 0x080c);
		udelay(20);
		r80c_w100b = ioread32(g_hw.dmt_base + 0x080c);

		m21_ghs_clean_setup(&g_hw);
		pr_info("econet_dmt_open: M21_1B 080c pre=%08x w100=%08x w101=%08x w100b=%08x slot17=%08x\n",
			r80c_pre, r80c_w100, r80c_w101, r80c_w100b,
			ioread32(g_hw.dmt_base + 0x1570));

		/* Unclipped tek ton t=45 (pwr=0x0080) ve DIAG_RAM gecikme testi */
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x00080000U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		nxt_pg = m21_load_tones_and_swap(&g_hw, &t45, 1U, 0x0080U);

		ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);
		for (k = 0; k < 12U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(20);
		}
		(void)m21_diag_read_sync(&g_hw, 10U);
		iowrite16(45U, g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
		lp0 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		udelay(60);
		lp60 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		udelay(90);
		lp150 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		udelay(150);
		lp300 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		udelay(300);
		lp600 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		udelay(900);
		lp1500 = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
		pr_info("econet_dmt_open: M21_1B_LAT t45 t0=%x t60=%x t150=%x t300=%x t600=%x t1500=%x | d44=%x d45=%x d46=%x\n",
			lp0, lp60, lp150, lp300, lp600, lp1500,
			m21_diag_read_sync(&g_hw, 44U),
			m21_diag_read_sync(&g_hw, 45U),
			m21_diag_read_sync(&g_hw, 46U));

		/* 6 loopback/RXFLTR kombinasyonu (pwr=0x0080, senkron DIAG_RAM) */
		for (ci = 0; ci < ARRAY_SIZE(cases); ci++) {
			ecnt_hal_set_digital_loopback(&g_hw, cases[ci].sys_lpbk, cases[ci].afe_dig);
			iowrite8(cases[ci].dnsamp, g_hw.dmt_base + 0x08c0);
			ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, cases[ci].rx_idx, 0x1000U);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);
			for (k = 0; k < 12U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(20);
			}
			txfm = ioread32(g_hw.dmt_base + 0x0894);
			afem = ioread32(g_hw.dmt_base + 0x0808);
			d17 = m21_diag_read_sync(&g_hw, 17U);
			d45 = m21_diag_read_sync(&g_hw, 45U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			d257 = m21_diag_read_sync(&g_hw, 257U);
			m21_diag_scan_peak(&g_hw, &pk_t, &pk_e);
			pr_info("econet_dmt_open: M21_1B %s s17=%08x txf=%08x afe=%08x | d17=%x d45=%x d96=%x d257=%x pk=#%u(%x)\n",
				cases[ci].tag, ioread32(g_hw.dmt_base + 0x1570),
				txfm, afem, d17, d45, d96, d257, pk_t, pk_e);
		}

		/* LPBK9_AFEDIG + RXFLTR=18 + dnsamp=0 ile pwr lineerlik testi (t=45) */
		ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		for (ti = 0; ti < ARRAY_SIZE(pwrs); ti++) {
			nxt_pg = m21_load_tones_and_swap(&g_hw, &t45, 1U, pwrs[ti]);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);
			for (k = 0; k < 10U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(20);
			}
			txfm = ioread32(g_hw.dmt_base + 0x0894);
			afem = ioread32(g_hw.dmt_base + 0x0808);
			d45 = m21_diag_read_sync(&g_hw, 45U);
			pr_info("econet_dmt_open: M21_1B_PWR pwr=%04x txf=%08x afe=%08x d45=%x d46=%x\n",
				pwrs[ti], txfm, afem, d45, m21_diag_read_sync(&g_hw, 46U));
		}

		/* Frekans taramasi (pwr=0x0080, senkron DIAG_RAM) */
		for (ti = 0; ti < ARRAY_SIZE(sweep_tones); ti++) {
			u16 t = sweep_tones[ti];
			u32 dself = 0;

			nxt_pg = m21_load_tones_and_swap(&g_hw, &t, 1U, 0x0080U);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);
			for (k = 0; k < 10U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(20);
			}
			txfm = ioread32(g_hw.dmt_base + 0x0894);
			afem = ioread32(g_hw.dmt_base + 0x0808);
			if (t < 512U)
				dself = m21_diag_read_sync(&g_hw, t);
			m21_diag_scan_peak(&g_hw, &pk_t, &pk_e);
			pr_info("econet_dmt_open: M21_1B_SWEEP t=%u txf=%08x afe=%08x self=%x pk=#%u(%x)\n",
				t, txfm, afem, dself, pk_t, pk_e);
		}
		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		return count;
	}
	if (sscanf(kbuf, "m21_2_echo_ghs %u %u %u %u", &val, &g_last_afe_addr, &g_last_afe_val, &val2) == 4) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u16 t_a43[] = { 9, 17, 25 };
		static const u16 t_ab43[] = { 9, 17, 25, 37, 45, 53 };
		static const u16 idxs[8] = { 9, 17, 25, 37, 45, 53, 72, 96 };
		u32 afe_mode = val;
		u8 rx_idx = (u8)g_last_afe_addr;
		u8 dnsamp = (u8)(g_last_afe_val ? 1U : 0U);
		u32 req_ms = val2 ? val2 : 3000U;
		u32 dv[8], r04 = 0, r09 = 0, r0a = 0, r19 = 0, r1a = 0;
		size_t k, n_it;
		u8 nxt_pg = 0;
		int step;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);

		if (afe_mode >= 1U) {
			u8 dac_low = (afe_mode >= 2U) ? 0x17U : 0x12U;

			ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
			ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, dac_low);
			ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
			ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
			ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
			iowrite8((afe_mode >= 2U) ? 1U : 0U, g_hw.dmt_base + 0x0800);
		}
		if (afe_mode == 3U) {
			ecnt_afe_write_bridge_slot(&g_hw, 0U, 0x00000c48U);
			ecnt_afe_write_bridge_slot(&g_hw, 1U, 0x00941240U);
			ecnt_afe_write_bridge_slot(&g_hw, 2U, 0x00000100U);
			ecnt_afe_write_bridge_slot(&g_hw, 3U, 0x00000000U);
			ecnt_afe_write_bridge_slot(&g_hw, 4U, 0x00000001U);
			ecnt_afe_write_bridge_slot(&g_hw, 5U, 0x01001100U);
			ecnt_afe_write_bridge_slot(&g_hw, 6U, 0x04000000U);
			ecnt_afe_write_bridge_slot(&g_hw, 7U, 0x00000000U);
		}

		ecnt_hal_afe_ext_read(&g_hw, 0x04U, &r04);
		ecnt_hal_afe_ext_read(&g_hw, 0x09U, &r09);
		ecnt_hal_afe_ext_read(&g_hw, 0x0aU, &r0a);
		ecnt_hal_afe_ext_read(&g_hw, 0x19U, &r19);
		ecnt_hal_afe_ext_read(&g_hw, 0x1aU, &r1a);

		iowrite8(dnsamp, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, rx_idx, 0x1000U);
		pr_info("econet_dmt_open: M21_2_CFG mode=%u rx_idx=%u dns=%u up=%u 080c=%08x 5d=(04:%02x 09:%02x 0a:%02x 19:%02x 1a:%02x)\n",
			afe_mode, rx_idx, dnsamp, ioread8(g_hw.dmt_base + 0x0800),
			ioread32(g_hw.dmt_base + 0x080c),
			r04 & 0xff, r09 & 0xff, r0a & 0xff, r19 & 0xff, r1a & 0xff);

		for (step = 0; step < 4; step++) {
			u16 pwr = (step == 0) ? 0U : 0x0fffU;
			u32 txfm, afem;

			if (step == 0 || step == 1)
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), pwr);
			else if (step == 2)
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_a43, ARRAY_SIZE(t_a43), pwr);
			else
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_ab43, ARRAY_SIZE(t_ab43), pwr);

			ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
			iowrite16(40U, g_hw.dmt_base + 0x0c50);
			iowrite16(56U, g_hw.dmt_base + 0x0c52);
			iowrite16(64U, g_hw.dmt_base + 0x0c54);
			ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
			ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
			iowrite8(0U, g_hw.dmt_base + 0x0880);
			iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
			iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);

			n_it = (step == 3) ? (req_ms / 25U) : 16U;
			if (n_it < 10U)
				n_it = 10U;
			if (n_it > 200U)
				n_it = 200U;
			for (k = 0; k < n_it; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(25);
			}
			for (k = 0; k < 8U; k++) {
				dv[k] = 0;
				ecnt_hal_diag_read_ram(&g_hw, idxs[k], &dv[k]);
			}
			txfm = ioread32(g_hw.dmt_base + 0x0894);
			afem = ioread32(g_hw.dmt_base + 0x0808);
			pr_info("econet_dmt_open: M21_2 s=%d 080c=%08x txf=%08x afe=%08x | 9=%x 17=%x 25=%x | 37=%x 45=%x 53=%x | 72=%x 96=%x\n",
				step, ioread32(g_hw.dmt_base + 0x080c), txfm, afem,
				dv[0], dv[1], dv[2], dv[3], dv[4], dv[5], dv[6], dv[7]);
		}

		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (1000U << 6), g_hw.dmt_base + 0x0500);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M21_2_ARMED 080c=%08x\n", ioread32(g_hw.dmt_base + 0x080c));
		return count;
	}
	if (sysfs_streq(kbuf, "m21_3_probe")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u16 t_a43[] = { 9, 17, 25 };
		static const u16 t_abv[] = { 9, 17, 25, 37, 45, 53, 944, 972, 999 };
		static const u16 tx_idxs[8] = { 9, 17, 25, 37, 45, 53, 72, 120 };
		static const u16 rx_idxs[7] = { 40, 56, 64, 72, 88, 96, 120 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		static const u32 dsl_slots[8] = {
			0x00000c48U, 0x00941240U, 0x00000100U, 0x00000000U,
			0x00000001U, 0x01001100U, 0x04000000U, 0x00000000U,
		};
		u32 dv[8], rv[7], txfm, afem;
		int mode, sig, dm, pass;
		size_t k;
		u8 nxt_pg = 0;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		/* HwIfftBitStealing(0x2aaa) -> 0x05c0..0x05c7 */
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);

		/* Part A: canli hat (LOOPBACK=0) surekli TX akarken echo ayrimi (mode=1 up=0, mode=2 up=1) */
		for (mode = 1; mode <= 2; mode++) {
			u8 dac_low = (mode == 2) ? 0x17U : 0x12U;

			ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
			ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, dac_low);
			ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
			ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
			ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
			iowrite8((mode == 2) ? 1U : 0U, g_hw.dmt_base + 0x0800);

			for (sig = 0; sig < 3; sig++) {
				u16 pwr = (sig == 0) ? 0U : 0x0fffU;

				if (sig == 2)
					nxt_pg = m21_load_tones_and_swap(&g_hw, t_a43, ARRAY_SIZE(t_a43), pwr);
				else
					nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), pwr);

				for (dm = 3; dm <= 4; dm++) {
					ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
					ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
					iowrite8((u8)dm, g_hw.dmt_base + 0x0c39);
					for (k = 0; k < 8U; k++) {
						if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
							ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
						msleep(15);
					}
					for (k = 0; k < 8U; k++) {
						if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
							ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
						iowrite16(tx_idxs[k], g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
						msleep(2);
						dv[k] = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
					}
					txfm = ioread32(g_hw.dmt_base + 0x0894);
					afem = ioread32(g_hw.dmt_base + 0x0808);
					pr_info("econet_dmt_open: M21_3A m=%d sig=%s dm=%d afe=%08x txf=%08x | 9=%x 17=%x 25=%x | 37=%x 45=%x 53=%x | 72=%x 120=%x\n",
						mode, sig == 0 ? "ZERO" : (sig == 1 ? "B43" : "A43"), dm,
						afem, txfm, dv[0], dv[1], dv[2], dv[3], dv[4], dv[5], dv[6], dv[7]);
				}
			}
		}

		/* Part B: mode=3 (dsl_slots) vs Showtime (st_slots) dijital loopback kontrolu */
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x12U);
		iowrite8(0U, g_hw.dmt_base + 0x0800);
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);
		for (pass = 0; pass < 2; pass++) {
			const u32 *sl = pass ? dsl_slots : st_slots;

			for (k = 0; k < 8U; k++)
				ecnt_afe_write_bridge_slot(&g_hw, (u8)k, sl[k]);
			ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 10U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			for (k = 0; k < 4U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				iowrite16(t_b43[k < 3U ? k : 2U], g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
				msleep(2);
				dv[k] = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
			}
			pr_info("econet_dmt_open: M21_3B slots=%s afe=%08x txf=%08x s17=%08x | 37=%x 45=%x 53=%x\n",
				pass ? "DSL_M3" : "SHOWTIME",
				ioread32(g_hw.dmt_base + 0x0808),
				ioread32(g_hw.dmt_base + 0x0894),
				ioread32(g_hw.dmt_base + 0x1570),
				dv[0], dv[1], dv[2]);
		}
		/* Showtime slotlarini geri yukle, loopback kapat */
		for (k = 0; k < 8U; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);

		/* Part C: A43+B43+V43 3000ms R-TONES-REQ -> QUIET sirasinda DSLAM C-TONES (40/56/64 & 72/88/96) taramasi */
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_abv, ARRAY_SIZE(t_abv), 0x0fffU);
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);
		iowrite8(3U, g_hw.dmt_base + 0x0c39);
		for (k = 0; k < 120U; k++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(25);
		}
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (2000U << 6), g_hw.dmt_base + 0x0500);
		for (pass = 0; pass < 5; pass++) {
			if (pass > 0)
				msleep(100);
			for (k = 0; k < 7U; k++)
				rv[k] = m21_diag_read_sync(&g_hw, rx_idxs[k]);
			pr_info("econet_dmt_open: M21_3C_CTONES p=%d afe=%08x c18=%08x c1c=%08x c30=%08x | 40=%x 56=%x 64=%x | 72=%x 88=%x 96=%x | 120=%x\n",
				pass, ioread32(g_hw.dmt_base + 0x0808),
				ioread32(g_hw.dmt_base + 0x0c18),
				ioread32(g_hw.dmt_base + 0x0c1c),
				ioread32(g_hw.dmt_base + 0x0c30),
				rv[0], rv[1], rv[2], rv[3], rv[4], rv[5], rv[6]);
		}
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		return count;
	}
	if (sysfs_streq(kbuf, "m21_4_ctones")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u16 t_ab43[] = { 9, 17, 25, 37, 45, 53 };
		static const u16 t_abv[] = { 9, 17, 25, 37, 45, 53, 944, 972, 999 };
		static const u16 chk72[8] = { 37, 45, 53, 71, 72, 73, 88, 96 };
		static const u16 chk_rx[7] = { 40, 56, 64, 72, 88, 96, 120 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		static const u32 dsl_slots[8] = {
			0x00000c48U, 0x00941240U, 0x00000100U, 0x00000000U,
			0x00000001U, 0x01001100U, 0x04000000U, 0x00000000U,
		};
		u32 dv[8], rv[7], pk_e = 0, v;
		u16 pk_t = 0, t;
		int c, step;
		size_t k;
		u8 nxt_pg = 0;

		m21_ghs_clean_setup(&g_hw);
		/* HwIfftBitStealing(0x2aaa) -> 0x05c0..0x05c7 */
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		/* GhsHwReset EN7556 mode=2 (dac=0x17, up=1) */
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		iowrite8(3U, g_hw.dmt_base + 0x0c39);

		/* A: t=72 gizemi — LPBK vs LINE_ST vs LINE_DSL (B43 ve ZERO) */
		for (c = 0; c < 4; c++) {
			const u32 *sl = (c == 3) ? dsl_slots : st_slots;
			bool lpbk = (c == 0);
			u16 pwr = (c == 1) ? 0U : 0x0fffU;

			for (k = 0; k < 8U; k++)
				ecnt_afe_write_bridge_slot(&g_hw, (u8)k, sl[k]);
			ecnt_hal_set_digital_loopback(&g_hw, lpbk ? 9U : 0U, lpbk);
			nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), pwr);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 10U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			for (k = 0; k < 8U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				iowrite16(chk72[k], g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
				msleep(2);
				dv[k] = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
			}
			pr_info("econet_dmt_open: M21_4A %s afe=%08x | 37=%x 45=%x 53=%x | 71=%x 72=%x 73=%x | 88=%x 96=%x\n",
				c == 0 ? "LPBK_B43" : (c == 1 ? "LINE_ST_ZERO" : (c == 2 ? "LINE_ST_B43" : "LINE_DSL_B43")),
				ioread32(g_hw.dmt_base + 0x0808),
				dv[0], dv[1], dv[2], dv[3], dv[4], dv[5], dv[6], dv[7]);
		}

		/* B: LINE_ST ve LINE_DSL uzerinde B43 / AB43 / ABV canli R-TONES-REQ -> anlik C-TONES taramasi */
		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		for (step = 0; step < 3; step++) {
			const u32 *sl = (step == 2) ? dsl_slots : st_slots;

			for (k = 0; k < 8U; k++)
				ecnt_afe_write_bridge_slot(&g_hw, (u8)k, sl[k]);
			if (step == 0)
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0800U);
			else if (step == 1)
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_ab43, ARRAY_SIZE(t_ab43), 0x0600U);
			else
				nxt_pg = m21_load_tones_and_swap(&g_hw, t_abv, ARRAY_SIZE(t_abv), 0x0600U);

			ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
			iowrite16(40U, g_hw.dmt_base + 0x0c50);
			iowrite16(56U, g_hw.dmt_base + 0x0c52);
			iowrite16(64U, g_hw.dmt_base + 0x0c54);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 60U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(25);
			}
			/* R-TONES-REQ AKARKEN (durmadan!) 40/56/64 & 72/88/96 oku */
			for (k = 0; k < 7U; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				iowrite16(chk_rx[k], g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
				msleep(2);
				rv[k] = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
			}
			/* En guclu RX bin'i (60..140 arasi) bul */
			pk_e = 0;
			pk_t = 0;
			for (t = 60U; t <= 140U; t++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				iowrite16(t, g_hw.dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
				usleep_range(350, 450);
				v = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RAM_DATA);
				if (v > pk_e) {
					pk_e = v;
					pk_t = t;
				}
			}
			pr_info("econet_dmt_open: M21_4B s=%d(%s) afe=%08x | 40=%x 56=%x 64=%x | 72=%x 88=%x 96=%x | 120=%x pk=#%u(%x)\n",
				step, step == 0 ? "ST_B43" : (step == 1 ? "ST_AB43" : "DSL_ABV"),
				ioread32(g_hw.dmt_base + 0x0808),
				rv[0], rv[1], rv[2], rv[3], rv[4], rv[5], rv[6], pk_t, pk_e);
		}

		/* C: Son durum (DSL_ABV) ile QUIET + IRQ19 DPSK dinle */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (2000U << 6), g_hw.dmt_base + 0x0500);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		return count;
	}
	if (sysfs_streq(kbuf, "m21_5_capture_cl")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		u32 d40, d56, d64, d72, d88, d96;
		u32 hit_carrier = 0U;
		int it, k;
		u8 nxt_pg;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		for (k = 0; k < 8; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		/* HwIfftBitStealing(0x2aaa) -> 0x05c0..0x05c7 */
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		/* GhsHwReset EN7556 mode=2 (dac=0x17, up=1) + RXFLTR=18 */
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);
		iowrite8(3U, g_hw.dmt_base + 0x0c39);
		/* Once sessizken (TX=0) kontrol et: DSLAM kendisi C-TONES basliyor mu? */
		d40 = m21_diag_read_sync(&g_hw, 40U);
		d56 = m21_diag_read_sync(&g_hw, 56U);
		d64 = m21_diag_read_sync(&g_hw, 64U);
		d72 = m21_diag_read_sync(&g_hw, 72U);
		d88 = m21_diag_read_sync(&g_hw, 88U);
		d96 = m21_diag_read_sync(&g_hw, 96U);
		pr_info("econet_dmt_open: M21_5_PRE afe=%08x | 40=%x 56=%x 64=%x | 72=%x 88=%x 96=%x\n",
			ioread32(g_hw.dmt_base + 0x0808), d40, d56, d64, d72, d88, d96);

		/* B43 R-TONES-REQ (pwr=0x0fff) yukle ve C-TONES yakalanana kadar izle */
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);
		iowrite8(3U, g_hw.dmt_base + 0x0c39);
		if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
			hit_carrier = 96U;
		else if (d40 > 0x10000U && d56 > 0x10000U && d64 > 0x10000U)
			hit_carrier = 64U;

		for (it = 0; it < 20 && !hit_carrier; it++) {
			for (k = 0; k < 8; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(20);
			}
			d40 = m21_diag_read_sync(&g_hw, 40U);
			d56 = m21_diag_read_sync(&g_hw, 56U);
			d64 = m21_diag_read_sync(&g_hw, 64U);
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			pr_info("econet_dmt_open: M21_5_POLL it=%d afe=%08x | 40=%x 56=%x 64=%x | 72=%x 88=%x 96=%x\n",
				it, ioread32(g_hw.dmt_base + 0x0808), d40, d56, d64, d72, d88, d96);
			if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit_carrier = 96U;
			else if (d40 > 0x10000U && d56 > 0x10000U && d64 > 0x10000U)
				hit_carrier = 64U;
		}

		/* Stok GhsRTone1 / GhsRSilent1 sirasi: hemen QUIET + FEQ pilot + PLL + DPSK=1 + IRQ19 */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (2000U << 6), g_hw.dmt_base + 0x0500);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, hit_carrier ? (u16)hit_carrier : 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M21_5_ARMED hit=%u d72=%x d88=%x d96=%x\n",
			hit_carrier, d72, d88, d96);
		return count;
	}
	if (sysfs_streq(kbuf, "m21_5b_unlock_cl")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		u32 afe, d37, d45, d53, d72, d88, d96, hit = 0;
		int k, it, ph;
		u8 nxt_pg;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		for (k = 0; k < 8; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);

		/* Faz 0: sadece clear_tx/rx_sticky, Faz 1: LPBK9(true) -> sonra Faz 2: LINE */
		for (ph = 0; ph < 3; ph++) {
			if (ph == 1)
				ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
			else if (ph == 2)
				ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 10; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			/* TX akarken oku */
			d37 = m21_diag_read_sync(&g_hw, 37U);
			d45 = m21_diag_read_sync(&g_hw, 45U);
			d53 = m21_diag_read_sync(&g_hw, 53U);
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			afe = ioread32(g_hw.dmt_base + 0x0808);
			pr_info("econet_dmt_open: M21_5B ph=%d afe=%08x txf=%08x | 37=%x 45=%x 53=%x | 72=%x 88=%x 96=%x\n",
				ph, afe, ioread32(g_hw.dmt_base + 0x0894),
				d37, d45, d53, d72, d88, d96);
			if (ph == 2 && d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}

		/* Canli hatta C-TONES yakalanana kadar (max ~4s) bekle, yakalaninca ANINDA DPSK ac */
		for (it = 0; it < 16 && !hit; it++) {
			for (k = 0; k < 8; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			afe = ioread32(g_hw.dmt_base + 0x0808);
			pr_info("econet_dmt_open: M21_5B_POLL it=%d afe=%08x | 72=%x 88=%x 96=%x\n",
				it, afe, d72, d88, d96);
			if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}

		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (2000U << 6), g_hw.dmt_base + 0x0500);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M21_5B_ARMED hit=%u afe=%08x d72=%x d88=%x d96=%x\n",
			hit, ioread32(g_hw.dmt_base + 0x0808), d72, d88, d96);
		return count;
	}
	if (sysfs_streq(kbuf, "m21_6_g994_cl")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		u32 d72 = 0, d88 = 0, d96 = 0, hit = 0;
		int k, it;
		u8 nxt_pg;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		for (k = 0; k < 8; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		iowrite8(3U, g_hw.dmt_base + 0x0c39);

		/* 1) R-TONES-REQ -> C-TONES (72/88/96) bekle */
		for (it = 0; it < 20 && !hit; it++) {
			for (k = 0; k < 8; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			pr_info("econet_dmt_open: M21_6_REQ it=%d afe=%08x | 72=%x 88=%x 96=%x\n",
				it, ioread32(g_hw.dmt_base + 0x0808), d72, d88, d96);
			if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}

		/* 2) R-SILENT1 (G.994.1: QUIET ~125ms) */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (500U << 6), g_hw.dmt_base + 0x0500);
		msleep(130);
		d72 = m21_diag_read_sync(&g_hw, 72U);
		d88 = m21_diag_read_sync(&g_hw, 88U);
		d96 = m21_diag_read_sync(&g_hw, 96U);
		pr_info("econet_dmt_open: M21_6_SIL1 hit=%u afe=%08x | 72=%x 88=%x 96=%x\n",
			hit, ioread32(g_hw.dmt_base + 0x0808), d72, d88, d96);

		/* 3) R-TONE1 (B43 yayini!) + DPSK=1 + IRQ19 topla (DSLAM C-GALF1 / CL gonderecek!) */
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		/* R-TONE1 (B43) surekli basarken DPSK_STREAM dolsun (~1.8s) */
		for (it = 0; it < 100 && atomic_read(&g_irq_dpsk_count) < (int)ECNT_IRQ_DPSK_CAP; it++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(20);
		}
		pr_info("econet_dmt_open: M21_6_DONE cnt=%d hit=%u afe=%08x\n",
			atomic_read(&g_irq_dpsk_count), hit, ioread32(g_hw.dmt_base + 0x0808));
		return count;
	}
	if (sysfs_streq(kbuf, "m21_7_cl_win")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		u32 d37, d45, d53, d72 = 0, d88 = 0, d96 = 0, hit = 0;
		int k, it, ph;
		u8 nxt_pg;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		for (k = 0; k < 8; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		iowrite8(2U, g_hw.dmt_base + 0x05c3);
		iowrite8(2U, g_hw.dmt_base + 0x05c2);
		iowrite8(2U, g_hw.dmt_base + 0x05c1);
		iowrite8(2U, g_hw.dmt_base + 0x05c0);
		iowrite8(2U, g_hw.dmt_base + 0x05c7);
		iowrite8(2U, g_hw.dmt_base + 0x05c6);
		iowrite8(2U, g_hw.dmt_base + 0x05c5);
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(40U, g_hw.dmt_base + 0x0c50);
		iowrite16(56U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c54);
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);

		/* M21.5b ile %100 dogrulanan ph=0 -> ph=1 (LPBK9) -> ph=2 (LINE) uyandirma dizisi */
		for (ph = 0; ph < 3; ph++) {
			if (ph == 1)
				ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
			else if (ph == 2)
				ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 10; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d37 = m21_diag_read_sync(&g_hw, 37U);
			d45 = m21_diag_read_sync(&g_hw, 45U);
			d53 = m21_diag_read_sync(&g_hw, 53U);
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			pr_info("econet_dmt_open: M21_7_PH ph=%d afe=%08x | 37=%x 45=%x 53=%x | 72=%x 88=%x 96=%x\n",
				ph, ioread32(g_hw.dmt_base + 0x0808), d37, d45, d53, d72, d88, d96);
			if (ph == 2 && d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}

		for (it = 0; it < 16 && !hit; it++) {
			for (k = 0; k < 8; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			pr_info("econet_dmt_open: M21_7_POLL it=%d afe=%08x | 72=%x 88=%x 96=%x\n",
				it, ioread32(g_hw.dmt_base + 0x0808), d72, d88, d96);
			if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}

		/* G.994.1 R-SILENT1 (~125ms QUIET) -> DSLAM tepkisini olc */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (500U << 6), g_hw.dmt_base + 0x0500);
		msleep(130);
		d72 = m21_diag_read_sync(&g_hw, 72U);
		d88 = m21_diag_read_sync(&g_hw, 88U);
		d96 = m21_diag_read_sync(&g_hw, 96U);
		pr_info("econet_dmt_open: M21_7_SIL1 hit=%u afe=%08x | 72=%x 88=%x 96=%x\n",
			hit, ioread32(g_hw.dmt_base + 0x0808), d72, d88, d96);

		/* R-TONE1 (B43) + DPSK=1 (carrier=96) + IRQ19 topla */
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		for (it = 0; it < 100 && atomic_read(&g_irq_dpsk_count) < (int)ECNT_IRQ_DPSK_CAP; it++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
			msleep(20);
		}
		pr_info("econet_dmt_open: M21_7_DONE cnt=%d hit=%u afe=%08x\n",
			atomic_read(&g_irq_dpsk_count), hit, ioread32(g_hw.dmt_base + 0x0808));
		return count;
	}
	if (sysfs_streq(kbuf, "m23_stock_ghs")) {
		m23_run_stock_ghs(false, false);
		return count;
	}
	if (sysfs_streq(kbuf, "m23_stock_ghs_cold")) {
		m23_run_stock_ghs(true, false);
		return count;
	}
	if (sysfs_streq(kbuf, "m30_vdsl2_disc")) {
		m30_run_vdsl2_disc();
		return count;
	}
	if (sysfs_streq(kbuf, "m35_vdsl2_tx")) {
		m35_run_vdsl2_tx();
		return count;
	}
	if (sysfs_streq(kbuf, "m35b_vdsl2_tx")) {
		m35b_run_vdsl2_tx();
		return count;
	}
	if (sysfs_streq(kbuf, "m35c_vdsl2_tx")) {
		m35c_run_vdsl2_tx();
		return count;
	}
	if (sysfs_streq(kbuf, "m35d_vdsl2_scan")) {
		m35d_run_vdsl2_scan();
		return count;
	}
	if (sysfs_streq(kbuf, "m35e_vdsl2_matrix")) {
		m35e_run_vdsl2_matrix();
		return count;
	}
	if (sysfs_streq(kbuf, "m35f_vdsl2_txpwr")) {
		m35f_run_vdsl2_txpwr();
		return count;
	}
	if (sysfs_streq(kbuf, "m35g_vdsl2_disc")) {
		m35g_run_vdsl2_disc();
		return count;
	}
	if (sysfs_streq(kbuf, "m35h_vdsl2_ctrl")) {
		m35h_run_vdsl2_ctrl();
		return count;
	}
	if (sysfs_streq(kbuf, "m35i_vdsl2_long")) {
		m35i_run_vdsl2_long();
		return count;
	}
	if (sysfs_streq(kbuf, "m35j_vdsl2_seq")) {
		m35j_run_vdsl2_seq();
		return count;
	}
	if (sysfs_streq(kbuf, "m35k_vdsl2_osig")) {
		m35k_run_vdsl2_osig();
		return count;
	}
	if (sysfs_streq(kbuf, "m35l_vdsl2_osig2")) {
		m35l_run_vdsl2_osig2();
		return count;
	}
	if (sysfs_streq(kbuf, "m35m_vdsl2_chdly_vcxo")) {
		m35m_run_vdsl2_chdly_vcxo();
		return count;
	}
	if (sysfs_streq(kbuf, "m35r_dry_regtest")) {
		m35r_run_dry_regtest();
		return count;
	}
	if (sysfs_streq(kbuf, "m35r_vdsl2_stock_cd1")) {
		m35r_run_vdsl2_stock_cd1();
		return count;
	}
	if (sysfs_streq(kbuf, "m35n_vdsl2_early_tx")) {
		m35n_run_vdsl2_early_tx();
		return count;
	}
	if (sysfs_streq(kbuf, "m22_stock_ghs")) {
		static const u16 t_b43[] = { 37, 45, 53 };
		static const u32 st_slots[8] = {
			0x00060cf8U, 0x01941240U, 0x00550133U, 0x08cfc1b7U,
			0x00000601U, 0x01f11007U, 0x00000000U, 0x70000000U,
		};
		u32 d37, d45, d53, d72 = 0, d88 = 0, d96 = 0, hit = 0;
		u32 rxt72, c18, c1c;
		int k, it, ph;
		u8 nxt_pg;

		ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
		m21_ghs_clean_setup(&g_hw);
		for (k = 0; k < 8; k++)
			ecnt_afe_write_bridge_slot(&g_hw, (u8)k, st_slots[k]);
		/* HwAfeA60928SetDslMode FIFO reset & GhsHwReset EN7556 mode=2 */
		iowrite8(1U, g_hw.dmt_base + 0x086b);
		iowrite8(0U, g_hw.dmt_base + 0x086b);
		iowrite8(1U, g_hw.dmt_base + 0x0805);
		iowrite8(0U, g_hw.dmt_base + 0x0806);
		iowrite8(1U, g_hw.dmt_base + 0x0873);
		iowrite8(0U, g_hw.dmt_base + 0x08c0);
		ecnt_afe_ext_rmw(&g_hw, 0x04U, 0x40U, 0x40U);
		ecnt_afe_ext_rmw(&g_hw, 0x09U, 0x3fU, 0x17U);
		ecnt_afe_ext_rmw(&g_hw, 0x0aU, 0x80U, 0x80U);
		ecnt_afe_ext_write(&g_hw, 0x19U, 0xa7U);
		ecnt_afe_ext_write(&g_hw, 0x1aU, 0xffU);
		iowrite8(1U, g_hw.dmt_base + 0x0800);
		/* GhsHwFilterReset (s1[929]==1): RX=18, PwrGain=0x01000000, DoutScale=0 */
		ecnt_vdsl_hw_apply_rxfltr_idx(&g_hw, 18U, 0x1000U);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(0x000f11b2U, g_hw.dmt_base + 0x0888);
		iowrite32(0x01000000U, g_hw.dmt_base + 0x0898);
		/* Dogru BE ton registerlari: B43=(72,88,96), A43=(0x0c50=56, 0x0c52=40, 0x0c56=64) */
		ecnt_ghs_hw_init_tones(&g_hw, 72U, 88U, 96U);
		iowrite16(56U, g_hw.dmt_base + 0x0c50);
		iowrite16(40U, g_hw.dmt_base + 0x0c52);
		iowrite16(64U, g_hw.dmt_base + 0x0c56);
		/* HwFeqTblCheck yontemiyle gercek readback (0x0a7a=1 ile oku, 0'a kapat) */
		iowrite8(0U, g_hw.dmt_base + 0x0a7b);
		iowrite8(1U, g_hw.dmt_base + 0x0a7a);
		rxt72 = ioread32(g_hw.dmt_base + 0x8000U + 72U * 4U);
		iowrite8(0U, g_hw.dmt_base + 0x0a7a);
		/* Sticky temizligi + ton yukleme */
		nxt_pg = m21_load_tones_and_swap(&g_hw, t_b43, ARRAY_SIZE(t_b43), 0x0fffU);
		/* M21.5b/M21.7 uyandirma gecisi: ph=0(LINE) -> ph=1(LPBK9) -> ph=2(LINE) */
		for (ph = 0; ph < 3; ph++) {
			if (ph == 1)
				ecnt_hal_set_digital_loopback(&g_hw, 9U, true);
			else if (ph == 2)
				ecnt_hal_set_digital_loopback(&g_hw, 0U, false);
			ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
			ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
			iowrite8(3U, g_hw.dmt_base + 0x0c39);
			for (k = 0; k < 10; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d37 = m21_diag_read_sync(&g_hw, 37U);
			d45 = m21_diag_read_sync(&g_hw, 45U);
			d53 = m21_diag_read_sync(&g_hw, 53U);
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			c1c = ioread32(g_hw.dmt_base + 0x0c1c);
			pr_info("econet_dmt_open: M22B_PH ph=%d afe=%08x c1c=%08x | 37=%x 45=%x 53=%x | 72=%x 88=%x 96=%x\n",
				ph, ioread32(g_hw.dmt_base + 0x0808), c1c, d37, d45, d53, d72, d88, d96);
			if (ph == 2 && d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}
		for (it = 0; it < 16 && !hit; it++) {
			for (k = 0; k < 8; k++) {
				if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
					ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
				msleep(15);
			}
			d72 = m21_diag_read_sync(&g_hw, 72U);
			d88 = m21_diag_read_sync(&g_hw, 88U);
			d96 = m21_diag_read_sync(&g_hw, 96U);
			c1c = ioread32(g_hw.dmt_base + 0x0c1c);
			pr_info("econet_dmt_open: M22B_POLL it=%d afe=%08x c1c=%08x | 72=%x 88=%x 96=%x\n",
				it, ioread32(g_hw.dmt_base + 0x0808), c1c, d72, d88, d96);
			if (d72 > 0x10000U && d88 > 0x10000U && d96 > 0x10000U)
				hit = 96U;
		}
		/* Stok GhsRSilent1 (tc3162_dmt.asm:0x204..0x3b4, 0x694..0x790): 3.0s QUIET + FEQ/PLL(96, fmt=1) */
		iowrite32((nxt_pg ? 0x01800000U : 0x00800000U) | (12000U << 6), g_hw.dmt_base + 0x0500);
		iowrite32(0U, g_hw.dmt_base + 0x0a00);
		iowrite32(0U, g_hw.dmt_base + 0x0a04);
		iowrite32(0U, g_hw.dmt_base + 0x0a08);
		iowrite32(0U, g_hw.dmt_base + 0x0a0c);
		iowrite32(0U, g_hw.dmt_base + 0x0a10);
		iowrite8(0U, g_hw.dmt_base + 0x0a29);   /* HwFeqSetPilotNum(0) */
		iowrite16(96U, g_hw.dmt_base + 0x0a2e);  /* HwFeqSetPilot1Index(96) */
		iowrite8(0x20U, g_hw.dmt_base + 0x0a37); /* HwFeqSetUThreshold(t_feq_uthresh[3]=0x20) */
		iowrite8(1U, g_hw.dmt_base + 0x0a35);    /* HwFeqSetStepSize(1, 0) */
		iowrite8(0U, g_hw.dmt_base + 0x0a36);
		iowrite8(1U, g_hw.dmt_base + 0x0a05);    /* HwFeqInitFeqCoeffStepSizeRam(1) */
		iowrite8(1U, g_hw.dmt_base + 0x0a06);    /* HwFeqUCalc(1, 0x3000) */
		iowrite8(1U, g_hw.dmt_base + 0x0a07);    /* HwFeqUCalc(1, 0x0700) */
		msleep(10);                              /* ~32 sembol (sym=10->42) */
		iowrite8(0U, g_hw.dmt_base + 0x0a07);    /* HwFeqUCalc(0, 0x0700) */
		iowrite8(0U, g_hw.dmt_base + 0x0a06);    /* HwFeqUCalc(0, 0x3000) */
		iowrite8(4U, g_hw.dmt_base + 0x0a0f);    /* HwFeqSetOpMode(0x0700, 4) */
		iowrite8(0U, g_hw.dmt_base + 0x0a0e);    /* HwFeqSetOpMode(0x3000, 0) */
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, 96U, 1U); /* HwPllFORMAT(1) for B43/VDSL2 */
		msleep(50);
		iowrite8(0U, g_hw.dmt_base + 0x0a0f);    /* HwFeqSetOpMode(0x0700, 0) */
		iowrite8(0U, g_hw.dmt_base + 0x0a0e);    /* HwFeqSetOpMode(0x3000, 0) */
		c18 = ioread32(g_hw.dmt_base + 0x0c18);
		c1c = ioread32(g_hw.dmt_base + 0x0c1c);
		/* GhsSelectRxAfeGain mantigi: FFTInterOverflow (0x0c1c bit 3) varsa RX kazancini dusur */
		if (c1c & BIT(3)) {
			ecnt_vdsl_hw_set_rx_gain(&g_hw, 0x0800U);
			msleep(10);
			pr_info("econet_dmt_open: M22B_OVF_GUARD c1c=%08x -> %08x rxg=0x0800\n",
				c1c, ioread32(g_hw.dmt_base + 0x0c1c));
			c1c = ioread32(g_hw.dmt_base + 0x0c1c);
		}
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M22B_ARMED hit=%u rxt72=%08x c18=%08x c1c=%08x fft=%08x/%08x\n",
			hit, rxt72, c18, c1c,
			ioread32(g_hw.dmt_base + 0x0580), ioread32(g_hw.dmt_base + 0x0584));
		return count;
	}
	if (sysfs_streq(kbuf, "m20_6_lpbk_sweep")) {
		/*
		 * M20.6: LOOPBACK=1 altinda tek ton frekans taramasi (RX_ADC_MAX + DIAG_RAM + TXFLTR/RXFLTR)
		 * Ayrica TXFLTR AllPass=1 vs 0 ve RXFLTR AllPass=1 vs 0 karsilastirmasi!
		 */
		static const u16 tones[] = { 17, 45, 96, 257, 450, 972 };
		u16 i, t;
		size_t ti, k;
		u8 cur_pg, nxt_pg;
		int ap;

		ecnt_hal_set_loopback(&g_hw, true);
		for (ap = 0; ap < 2; ap++) {
			/* ap=0: normal TXFLTR/RXFLTR, ap=1: TXFLTR AllPass=1 + RXFLTR 0x08c1=1 */
			iowrite8(ap ? 1U : 0U, g_hw.dmt_base + 0x0881);
			iowrite8(ap ? 1U : 0U, g_hw.dmt_base + 0x08c1);
			for (ti = 0; ti < ARRAY_SIZE(tones); ti++) {
				u32 txfm, afem, dv_self = 0, dv_p = 0, pk_e = 0, v = 0;
				u16 pk_t = 0;

				t = tones[ti];
				ecnt_ghs_hw_tx_quiet(&g_hw, 40U);
				msleep(20);

				iowrite16(0U, g_hw.dmt_base + 0x0e02);
				iowrite16(1023U, g_hw.dmt_base + 0x0e00);
				iowrite16(1024U, g_hw.dmt_base + 0x0e46);
				iowrite16(1024U, g_hw.dmt_base + 0x001e);
				iowrite16(0U, g_hw.dmt_base + 0x0e82);
				iowrite16(511U, g_hw.dmt_base + 0x0e80);
				iowrite16(512U, g_hw.dmt_base + 0x0ec6);
				iowrite16(512U, g_hw.dmt_base + 0x001c);
				iowrite8(1U, g_hw.dmt_base + 0x0023);

				for (i = 0; i < 2520U; i++) {
					u32 g = (i == t) ? (0x0fffU << 16) : 0U;

					iowrite32(g | (i & 0x0fffU), g_hw.dmt_base + 0xc000U + ((u32)i * 4U));
				}
				cur_pg = ioread8(g_hw.dmt_base + 0x0407) & 1U;
				nxt_pg = cur_pg ? 0U : 1U;
				iowrite32((nxt_pg ? 0x01c00040U : 0x00c00040U), g_hw.dmt_base + 0x0500);
				msleep(20);

				iowrite8(0U, g_hw.dmt_base + 0x0880);
				iowrite32(0x00080000U, g_hw.dmt_base + 0x0888);
				iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
				ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
				ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
				ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false);

				for (k = 0; k < 12U; k++) {
					if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
						ecnt_ghs_hw_tx_rtones_req(&g_hw, nxt_pg != 0U);
					msleep(20);
				}
				txfm = ioread32(g_hw.dmt_base + 0x0894);
				afem = ioread32(g_hw.dmt_base + 0x0808);
				if (t < 512U)
					ecnt_hal_diag_read_ram(&g_hw, t, &dv_self);
				ecnt_hal_diag_read_ram(&g_hw, 257U, &dv_p);
				/* Hizli peak tarama (step 4 = 128 nokta = ~8ms) */
				for (i = 0; i < 512U; i += 4U) {
					v = 0;
					ecnt_hal_diag_read_ram(&g_hw, i, &v);
					if (v > pk_e) {
						pk_e = v;
						pk_t = i;
					}
				}
				pr_info("econet_dmt_open: M20_6 ap=%d t=%u txf=%08x afe=%08x | self=%x d257=%x pk=#%u(%x)\n",
					ap, t, txfm, afem, dv_self, dv_p, pk_t, pk_e);
			}
		}
		iowrite8(0U, g_hw.dmt_base + 0x0881);
		iowrite8(0U, g_hw.dmt_base + 0x08c1);
		ecnt_hal_set_loopback(&g_hw, false);
		return count;
	}
	if (sysfs_streq(kbuf, "m19_4_diag")) {
		/*
		 * M19.4 kesin teshis (0.3 sn):
		 * 1) SYS/FFT/Window/TXFLTR/AFE register anlik durumu
		 * 2) TXFLTR coef[0..15] readback (stok/reset) -> ecnt_vdsl_hw_apply_txfltr_ghs_1(0x00040000, 0x00800000) -> readback
		 * 3) DIAG_RAM_ADDR (0x0c3a) / DATA (0x0c3c) gecikme & cift okuma testi
		 */
		u32 c0[8], c1[8];
		u16 idxs[8] = { 36, 40, 56, 64, 72, 88, 96, 257 };
		size_t i;

		pr_info("econet_dmt_open: M19_4_REGS sys14=%08x sys18=%08x sys28=%08x sys2c=%08x win7a0=%08x afe800=%08x tx880=%08x tx888=%08x tx898=%08x\n",
			ioread32(g_hw.dmt_base + 0x0014),
			ioread32(g_hw.dmt_base + 0x0018),
			ioread32(g_hw.dmt_base + 0x0028),
			ioread32(g_hw.dmt_base + 0x002c),
			ioread32(g_hw.dmt_base + 0x07a0),
			ioread32(g_hw.dmt_base + 0x0800),
			ioread32(g_hw.dmt_base + 0x0880),
			ioread32(g_hw.dmt_base + 0x0888),
			ioread32(g_hw.dmt_base + 0x0898));
		pr_info("econet_dmt_open: M19_4_DIAG_REGS c38=%08x c3c=%08x c40=%08x c44=%08x\n",
			ioread32(g_hw.dmt_base + 0x0c38),
			ioread32(g_hw.dmt_base + 0x0c3c),
			ioread32(g_hw.dmt_base + 0x0c40),
			ioread32(g_hw.dmt_base + 0x0c44));

		/* 1) TXFLTR readback BEFORE writing */
		for (i = 0; i < 8; i++) {
			iowrite8((u8)i, g_hw.dmt_base + 0x088f);
			c0[i] = ioread32(g_hw.dmt_base + 0x0890);
		}
		pr_info("econet_dmt_open: TXF_COEF_PRE  [0..7]=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			c0[0], c0[1], c0[2], c0[3], c0[4], c0[5], c0[6], c0[7]);
		for (i = 0; i < 8; i++) {
			iowrite8((u8)(i + 77), g_hw.dmt_base + 0x088f);
			c1[i] = ioread32(g_hw.dmt_base + 0x0890);
		}
		pr_info("econet_dmt_open: TXF_COEF_PRE  [77..84]=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			c1[0], c1[1], c1[2], c1[3], c1[4], c1[5], c1[6], c1[7]);

		/* 2) DIAG_RAM read modes */
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false); /* DIAG_MODE=3 */
		msleep(120);
		for (i = 0; i < 8; i++) {
			u32 v_imm, v_dly, v_2nd;

			iowrite16(idxs[i], g_hw.dmt_base + 0x0c3a);
			v_imm = ioread32(g_hw.dmt_base + 0x0c3c);
			udelay(100);
			v_dly = ioread32(g_hw.dmt_base + 0x0c3c);
			v_2nd = ioread32(g_hw.dmt_base + 0x0c3c);
			pr_info("econet_dmt_open: DRAM_T #%u imm=%08x dly100us=%08x 2nd=%08x\n",
				idxs[i], v_imm, v_dly, v_2nd);
		}
		/* 3) Write HwTxFltrReset(1, 85) and readback */
		ecnt_vdsl_hw_apply_txfltr_ghs_1(&g_hw, 0x00040000U, 0x00800000U);
		for (i = 0; i < 8; i++) {
			iowrite8((u8)i, g_hw.dmt_base + 0x088f);
			c0[i] = ioread32(g_hw.dmt_base + 0x0890);
		}
		pr_info("econet_dmt_open: TXF_COEF_POST [0..7]=%08x %08x %08x %08x %08x %08x %08x %08x\n",
			c0[0], c0[1], c0[2], c0[3], c0[4], c0[5], c0[6], c0[7]);
		return count;
	}
	if (sscanf(kbuf, "m19_4_exact %u %x %x %u", &val, &g_last_afe_addr, &g_last_afe_val, &val2) == 4) {
		/*
		 * m19_4_exact <set:0=A43Hi,1=A43Lo,2=B43> <pwr_hex> <gain_hex> <flags>
		 * flags bit0: EN7556 SetDslMode (5d[13]|=0x04, 5d[16]|=0x02)
		 * flags bit1: GhsHwDmtSysReset CP=0, Win=0, xDSLMode=3, BitStealing=0x2aaa
		 * flags bit2: annex=1 (TxIdft=7, TxIfft=0, xDSLMode=0, TxBand=0..1023, TxUpShift=1)
		 */
		u16 t0, t1, t2, pwr = (u16)(g_last_afe_addr & 0x0fffU);
		u32 gain = g_last_afe_val;
		u32 s0, s4, txfm, txc, txo, afem;
		size_t i;

		if (val == 1U) {
			t0 = 40U; t1 = 56U; t2 = 64U;
		} else if (val == 2U) {
			t0 = ECNT_GHS_B43_TONE0; t1 = ECNT_GHS_B43_TONE1; t2 = ECNT_GHS_B43_TONE2;
		} else {
			t0 = ECNT_GHS_A43_TONE0; t1 = ECNT_GHS_A43_TONE1; t2 = ECNT_GHS_A43_TONE2;
		}

		/* Onceki SymGen kuyrugunu temizle */
		ecnt_ghs_hw_tx_quiet(&g_hw, 200U);
		msleep(80);

		if (val2 & 2U) {
			/* Birebir GhsHwDmtSysReset */
			iowrite16(0U, g_hw.dmt_base + 0x002a);
			iowrite16(0U, g_hw.dmt_base + 0x0028);
			iowrite16(0U, g_hw.dmt_base + 0x002e);
			iowrite16(0U, g_hw.dmt_base + 0x002c);
			if (val2 & 4U) {
				iowrite8(7U, g_hw.dmt_base + 0x0015); /* TxIdft=7 */
				iowrite8(0U, g_hw.dmt_base + 0x001b); /* TxIfft=0 */
				iowrite8(4U, g_hw.dmt_base + 0x001a); /* RxIdft=4 */
				iowrite8(2U, g_hw.dmt_base + 0x0019); /* RxFft=2 */
				iowrite8(0U, g_hw.dmt_base + 0x0017); /* xDSLMode=0 */
				iowrite8(1U, g_hw.dmt_base + 0x0800); /* TxUpShift=1 */
			} else {
				iowrite8(0U, g_hw.dmt_base + 0x0015); /* TxIdft=0 */
				iowrite8(2U, g_hw.dmt_base + 0x001b); /* TxIfft=2 */
				iowrite8(4U, g_hw.dmt_base + 0x001a); /* RxIdft=4 */
				iowrite8(2U, g_hw.dmt_base + 0x0019); /* RxFft=2 */
				iowrite8(3U, g_hw.dmt_base + 0x0017); /* xDSLMode=3 */
				iowrite8(0U, g_hw.dmt_base + 0x0800); /* TxUpShift=0 */
			}
			iowrite32(48U, g_hw.dmt_base + 0x051c);
			iowrite32(6U, g_hw.dmt_base + 0x0520);
			/* HwIfftBitStealing(0x2aaa) -> tum 2-bit alanlar = 2 */
			iowrite8(2U, g_hw.dmt_base + 0x05c3);
			iowrite8(2U, g_hw.dmt_base + 0x05c2);
			iowrite8(2U, g_hw.dmt_base + 0x05c1);
			iowrite8(2U, g_hw.dmt_base + 0x05c0);
			iowrite8(2U, g_hw.dmt_base + 0x05c7);
			iowrite8(2U, g_hw.dmt_base + 0x05c6);
			iowrite8(2U, g_hw.dmt_base + 0x05c5);
			iowrite8(0U, g_hw.dmt_base + 0x07a0); /* RxWindowActive(0) */
		}
		if (val2 & 1U) {
			/* HwAfeA60928SetDslMode EN7556 ek bitleri */
			ecnt_afe_ext_rmw(&g_hw, 0x13, 0x04, 0x04);
			ecnt_afe_ext_rmw(&g_hw, 0x16, 0x02, 0x02);
		}

		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, t0, t1, t2, pwr);
		ecnt_ghs_hw_init_tones(&g_hw, t0, t1, t2);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite8(0U, g_hw.dmt_base + 0x0880);
		iowrite32(gain, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		for (i = 0; i < 20; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		s0 = ioread32(g_hw.dmt_base + 0x0500);
		s4 = ioread32(g_hw.dmt_base + 0x0504);
		txfm = ioread32(g_hw.dmt_base + 0x0894);
		txc  = ioread32(g_hw.dmt_base + 0x0884);
		txo  = ioread32(g_hw.dmt_base + 0x089c);
		afem = ioread32(g_hw.dmt_base + 0x0808);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000U);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, t2, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M19_4_EXACT set=%u(%u/%u/%u) flags=%u pwr=%04x gain=%08x s0=%08x s4=%08x | txf=%08x txc=%08x txo=%08x afe=%08x\n",
			val, t0, t1, t2, val2, pwr, gain, s0, s4, txfm, txc, txo, afem);
		return count;
	}
	if (sscanf(kbuf, "m19_tx_run %u %x %x", &val, &g_last_afe_addr, &g_last_afe_val) == 3) {
		/*
		 * m19_tx_run <tone_set:0=A43Hi,1=A43Lo,2=B43> <pwr_hex> <gain_hex>
		 * Stok TXFLTR katsayilarini bozmadan clipping'siz R-TONES-REQ (500ms) -> QUIET(1000) -> IRQ19
		 */
		u16 t0, t1, t2, pwr = (u16)(g_last_afe_addr & 0x0fffU);
		u32 gain = g_last_afe_val;
		u32 s0, s4, txfm, txc, txo, afem;
		size_t i;

		if (val == 1U) {
			t0 = 40U; t1 = 56U; t2 = 64U;
		} else if (val == 2U) {
			t0 = ECNT_GHS_B43_TONE0; t1 = ECNT_GHS_B43_TONE1; t2 = ECNT_GHS_B43_TONE2;
		} else {
			t0 = ECNT_GHS_A43_TONE0; t1 = ECNT_GHS_A43_TONE1; t2 = ECNT_GHS_A43_TONE2;
		}

		ecnt_ghs_hw_init_tx_qam_and_band(&g_hw, t0, t1, t2, pwr);
		ecnt_ghs_hw_init_tones(&g_hw, t0, t1, t2);
		ecnt_ghs_hw_set_qam_pwr(&g_hw, ECNT_DMT_QAM_RMS_4QAM_VAL);
		ecnt_vdsl_hw_set_txfltr_allpass(&g_hw, false, false);
		iowrite32(gain, g_hw.dmt_base + 0x0888);
		iowrite32(0x00800000U, g_hw.dmt_base + 0x0898);
		ecnt_vdsl_hw_clear_tx_sticky(&g_hw);
		ecnt_vdsl_hw_clear_rx_sticky(&g_hw);
		for (i = 0; i < 20; i++) {
			if (ecnt_hal_symgen_free_state_size(&g_hw) > 0)
				ecnt_ghs_hw_tx_rtones_req(&g_hw, false);
			msleep(25);
		}
		s0 = ioread32(g_hw.dmt_base + 0x0500);
		s4 = ioread32(g_hw.dmt_base + 0x0504);
		txfm = ioread32(g_hw.dmt_base + 0x0894);
		txc  = ioread32(g_hw.dmt_base + 0x0884);
		txo  = ioread32(g_hw.dmt_base + 0x089c);
		afem = ioread32(g_hw.dmt_base + 0x0808);
		ecnt_ghs_hw_tx_quiet(&g_hw, 1000U);
		ecnt_ghs_hw_lock_carrier_pll(&g_hw, t2, g_ghs_pll_fmt);
		ecnt_hal_set_int_mask_all(&g_hw, false);
		g_irq_dpsk_armed = false;
		atomic_set(&g_irq_dpsk_count, 0);
		g_irq_dpsk_last_sym = -1;
		atomic_set(&g_irq_count, 0);
		atomic_set(&g_irq_first_sym, -1);
		g_irq_limit = (int)ECNT_IRQ_DPSK_CAP;
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
		ecnt_hal_clear_isr(&g_hw, 0xff);
		g_irq_dpsk_armed = true;
		ecnt_irq_enable_once(g_irq_num);
		ecnt_ghs_hw_set_single_int_mask(&g_hw);
		ecnt_dmt_kick_set(true);
		pr_info("econet_dmt_open: M19_3_RUN set=%u(%u/%u/%u) pwr=%04x gain=%08x s0=%08x s4=%08x | txf=%08x txc=%08x txo=%08x afe=%08x\n",
			val, t0, t1, t2, pwr, gain, s0, s4, txfm, txc, txo, afem);
		return count;
	}
	if (sysfs_streq(kbuf, "tx_qam_dump")) {
		pr_info("econet_dmt_open: TX_BAND0=0x%08x tot=0x%04x sys_tx=0x%04x | RX_BAND0=0x%08x tot=0x%04x sys_rx=0x%04x\n",
			ioread32(g_hw.dmt_base + 0x0e3c),
			ioread16(g_hw.dmt_base + 0x0e7e),
			ioread16(g_hw.dmt_base + 0x001e),
			ioread32(g_hw.dmt_base + 0x0ebc),
			ioread16(g_hw.dmt_base + 0x0efe),
			ioread16(g_hw.dmt_base + 0x001c));
		pr_info("econet_dmt_open: TX_QAM[0..3]=%08x %08x %08x %08x | [72]=%08x [88]=%08x [96]=%08x [257]=%08x\n",
			ioread32(g_hw.dmt_base + 0xc000),
			ioread32(g_hw.dmt_base + 0xc004),
			ioread32(g_hw.dmt_base + 0xc008),
			ioread32(g_hw.dmt_base + 0xc00c),
			ioread32(g_hw.dmt_base + 0xc000 + 72 * 4),
			ioread32(g_hw.dmt_base + 0xc000 + 88 * 4),
			ioread32(g_hw.dmt_base + 0xc000 + 96 * 4),
			ioread32(g_hw.dmt_base + 0xc000 + 257 * 4));
		return count;
	}
	if (sysfs_streq(kbuf, "ghs_lock_dump")) {
		pr_info("econet_dmt_open: LOCK_DUMP feq_0a0c=%08x pilot_0a28=%08x p1_0a2c=%08x pll_0ac0=%08x pll_0ac8=%08x diag_0c08=%08x\n",
			ioread32(g_hw.dmt_base + 0x0a0c),
			ioread32(g_hw.dmt_base + 0x0a28),
			ioread32(g_hw.dmt_base + 0x0a2c),
			ioread32(g_hw.dmt_base + 0x0ac0),
			ioread32(g_hw.dmt_base + 0x0ac8),
			ioread32(g_hw.dmt_base + 0x0c08));
		return count;
	}
	if (sysfs_streq(kbuf, "afe_en7556_full")) {
		u32 ok = 0, err = 0;
		u32 r01 = 0, r12 = 0, r13 = 0, r14 = 0, r15 = 0, r19 = 0, r1a = 0;

		rc = ecnt_afe_init_en7556_full_showtime(&g_hw, &ok, &err);
		ecnt_hal_afe_ext_read(&g_hw, 0x01, &r01);
		ecnt_hal_afe_ext_read(&g_hw, 0x12, &r12);
		ecnt_hal_afe_ext_read(&g_hw, 0x13, &r13);
		ecnt_hal_afe_ext_read(&g_hw, 0x14, &r14);
		ecnt_hal_afe_ext_read(&g_hw, 0x15, &r15);
		ecnt_hal_afe_ext_read(&g_hw, 0x19, &r19);
		ecnt_hal_afe_ext_read(&g_hw, 0x1a, &r1a);
		pr_info("econet_dmt_open: AFE_EN7556_FULL rc=%d ok=%u err=%u rb=(01=%02x,12=%02x,13=%02x,14=%02x,15=%02x,19=%02x,1a=%02x)\n",
			rc, ok, err, r01 & 0xff, r12 & 0xff, r13 & 0xff,
			r14 & 0xff, r15 & 0xff, r19 & 0xff, r1a & 0xff);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "diag_ram_top8")) {
		struct ecnt_ghs_tone_peak top[8];
		u16 t, j, k;

		memset(top, 0, sizeof(top));
		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false); /* DIAG_MODE=3, DPSK=0 */
		msleep(150);
		for (t = 0; t < 512; t++) {
			u32 v = 0;

			ecnt_hal_diag_read_ram(&g_hw, t, &v);
			for (j = 0; j < 8; j++) {
				if (v > top[j].energy) {
					for (k = 7; k > j; k--)
						top[k] = top[k - 1];
					top[j].idx = t;
					top[j].energy = v;
					break;
				}
			}
		}
		pr_info("econet_dmt_open: DIAG_TOP8 #1=%u(%x) #2=%u(%x) #3=%u(%x) #4=%u(%x) #5=%u(%x) #6=%u(%x) #7=%u(%x) #8=%u(%x)\n",
			top[0].idx, top[0].energy, top[1].idx, top[1].energy,
			top[2].idx, top[2].energy, top[3].idx, top[3].energy,
			top[4].idx, top[4].energy, top[5].idx, top[5].energy,
			top[6].idx, top[6].energy, top[7].idx, top[7].energy);
		return count;
	}
	if (sysfs_streq(kbuf, "diag_ram_win_m3")) {
		static const struct {
			const char *name;
			u16 start, end, t0, t1, t2;
		} wins[] = {
			{ "A43-Lo", 36, 68, 40, 56, 64 },
			{ "A43-Hi", 68, 100, 72, 88, 96 },
			{ "B43-257", 252, 262, 256, 257, 258 },
			{ "B43-383", 378, 388, 382, 383, 384 },
			{ "B43-511", 504, 511, 509, 510, 511 },
		};
		size_t w;

		ecnt_ghs_hw_enable_dpsk_rx(&g_hw, false); /* DIAG_MODE=3, DPSK=0 */
		msleep(150);
		for (w = 0; w < ARRAY_SIZE(wins); w++) {
			u16 t, pk_t = wins[w].start;
			u32 pk_e = 0, e0 = 0, e1 = 0, e2 = 0, v = 0;

			for (t = wins[w].start; t <= wins[w].end; t++) {
				v = 0;
				ecnt_hal_diag_read_ram(&g_hw, t, &v);
				if (v > pk_e) {
					pk_e = v;
					pk_t = t;
				}
				if (t == wins[w].t0)
					e0 = v;
				if (t == wins[w].t1)
					e1 = v;
				if (t == wins[w].t2)
					e2 = v;
			}
			pr_info("econet_dmt_open: DIAG_M3 %s peak=#%u(0x%08x) | #%u=0x%08x #%u=0x%08x #%u=0x%08x\n",
				wins[w].name, pk_t, pk_e,
				wins[w].t0, e0, wins[w].t1, e1, wins[w].t2, e2);
		}
		return count;
	}
	if (sysfs_streq(kbuf, "afe_en7556_init")) {
		struct ecnt_afe_en7556_report rpt;

		rc = ecnt_afe_init_en7556_vdsl(&g_hw, &rpt);
		pr_info("econet_dmt_open: AFE_EN7556_INIT rc=%d 2e=0x%02x ok=%u err=%u rb=(00=%02x,02=%02x,04=%02x,06=%02x,09=%02x,11=%02x,16=%02x,1f=%02x)\n",
			rc, rpt.reg_2e, rpt.applied, rpt.errors,
			rpt.readback_00, rpt.readback_02, rpt.readback_04,
			rpt.readback_06, rpt.readback_09, rpt.readback_11,
			rpt.readback_16, rpt.readback_1f);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_live_v43")) {
		rc = ecnt_run_ghs_live_capture(ECNT_GHS_B43_TONE0,
					       ECNT_GHS_B43_TONE1,
					       ECNT_GHS_B43_TONE2);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "ghs_live_a43")) {
		rc = ecnt_run_ghs_live_capture(ECNT_GHS_A43_TONE0,
					       ECNT_GHS_A43_TONE1,
					       ECNT_GHS_A43_TONE2);
		return rc ? rc : (ssize_t)count;
	}
	if (sysfs_streq(kbuf, "vdsl_17a_apply")) {
		rc = ecnt_vdsl_hw_apply_17a_bandplan(&g_hw);
		if (!rc)
			rc = ecnt_vdsl_hw_apply_17a_timing(&g_hw);
		pr_info("econet_dmt_open: VDSL_17A_APPLY rc=%d us1=0x%08x us2=0x%08x pilot=%u cp0=0x%08x cp1=0x%08x rxtpstc=0x%08x\n",
			rc,
			ioread32(g_hw.dmt_base + ECNT_DMT_BAND_US1),
			ioread32(g_hw.dmt_base + ECNT_DMT_BAND_US2),
			ioread32(g_hw.dmt_base + ECNT_DMT_FEQ_PILOT1_IDX),
			ioread32(g_hw.dmt_base + ECNT_DMT_SYS_CP_CE_1),
			ioread32(g_hw.dmt_base + ECNT_DMT_SYS_CP_CE_2),
			ioread32(g_hw.dmt_base + ECNT_DMT_RXTPSTC_MODE));
		return rc ? rc : (ssize_t)count;
	}
	return -EINVAL;
}

static const struct file_operations ecnt_dmt_open_m2_cmd_fops = {
	.owner = THIS_MODULE,
	.write = ecnt_dmt_open_m2_cmd_write,
};

static irqreturn_t ecnt_dmt_open_irq(int irq, void *dev_id)
{
	struct ecnt_dmt_hw *hw = dev_id;
	int cnt = atomic_inc_return(&g_irq_count);
	u32 sts, sym;

	sts = ioread32(hw->dmt_base + ECNT_DMT_SYS_INT_STATUS);
	sym = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT) &
	      ECNT_DMT_DIAG_SYM_MASK;
	if (g_irq_vdsl_soc_armed && (int)sym != g_irq_vdsl_soc_last_sym) {
		int sidx = atomic_fetch_inc(&g_irq_vdsl_soc_count);
		u32 c20 = ioread32(hw->dmt_base + 0x0c20U);
		u32 c24 = ioread32(hw->dmt_base + 0x0c24U);

		g_irq_vdsl_soc_last_sym = (int)sym;
		if (g_irq_vdsl_watch_mode) {
			u8 b0 = (u8)(c20 & 0xffU);
			u8 b1 = (u8)((c20 >> 8) & 0xffU);
			u8 b2 = (u8)((c20 >> 16) & 0xffU);
			u8 b3 = (u8)((c20 >> 24) & 0xffU);
			u32 c30 = ioread32(hw->dmt_base + 0x0c30U);
			bool is_neq4 = (b0 != b1 || b1 != b2 || b2 != b3);
			bool is_oth = (b0 != 0x7eU && b0 != 0x81U &&
				       b0 != 0x17U && b0 != 0xe8U);

			if (g_irq_vdsl_bhist[b0] == 0U)
				g_irq_vdsl_c20_b0_uniq++;
			g_irq_vdsl_bhist[b0]++;
			g_irq_vdsl_rvb_or |= (c30 & 0x0000000fU);
			if (c30 & 0x00000001U)
				g_irq_vdsl_rvb_low1_cnt++;

			if (sidx == 0 || c20 != g_irq_vdsl_w_prev) {
				g_irq_vdsl_w_chg++;
				g_irq_vdsl_w_prev = c20;
			}
			if (is_neq4)
				g_irq_vdsl_w_neq4++;
			if (b0 == 0x7eU)
				g_irq_vdsl_w_7e++;
			else if (b0 == 0x81U)
				g_irq_vdsl_w_81++;
			else if (b0 == 0x17U || b0 == 0xe8U)
				g_irq_vdsl_w_q90++;
			else
				g_irq_vdsl_w_oth++;

			if (is_oth || is_neq4) {
				int eidx = atomic_fetch_inc(&g_irq_vdsl_ev_cnt);

				if (eidx < (int)ECNT_VDSL_EV_CAP) {
					g_irq_vdsl_ev_c20[eidx] = c20;
					g_irq_vdsl_ev_c24[eidx] = c24;
					g_irq_vdsl_ev_idx[eidx] = (u32)sidx;
					g_irq_vdsl_ev_sym[eidx] = (u16)sym;
				}
			}
			if (g_irq_vdsl_ring_mode) {
				u32 ridx = (u32)sidx & (ECNT_VDSL_SOC_CAP - 1U);

				g_irq_vdsl_soc_c20[ridx] = c20;
				g_irq_vdsl_soc_c24[ridx] = c24;
				g_irq_vdsl_soc_sym[ridx] = (u16)sym;
			} else if (sidx < (int)ECNT_VDSL_SOC_CAP) {
				g_irq_vdsl_soc_c20[sidx] = c20;
				g_irq_vdsl_soc_c24[sidx] = c24;
				g_irq_vdsl_soc_sym[sidx] = (u16)sym;
			}
		} else if (sidx < (int)ECNT_VDSL_SOC_CAP) {
			g_irq_vdsl_soc_c20[sidx] = c20;
			g_irq_vdsl_soc_c24[sidx] = c24;
			g_irq_vdsl_soc_sym[sidx] = (u16)sym;
			if (sidx + 1 == (int)ECNT_VDSL_SOC_CAP) {
				g_irq_vdsl_soc_armed = false;
				WRITE_ONCE(g_dmt_kick_on, false);
				ecnt_hal_set_int_mask_all(hw, false);
				ecnt_irq_disable_once(irq);
			}
		} else {
			g_irq_vdsl_soc_armed = false;
		}
	} else if (g_irq_dpsk_armed && (int)sym != g_irq_dpsk_last_sym) {
		int idx = atomic_fetch_inc(&g_irq_dpsk_count);

		if (g_irq_dpsk_last_sym >= 0 && g_irq_ghs_active) {
			u32 delta = (sym - (u32)g_irq_dpsk_last_sym) &
				    ECNT_DMT_DIAG_SYM_MASK;

			if (delta > 1U && delta < 256U)
				atomic_add((int)(delta - 1U), &g_irq_dpsk_drops);
		}
		if (idx < (int)ECNT_IRQ_DPSK_CAP) {
			u8 raw = ecnt_ghs_hw_read_dpsk(hw);

			g_irq_dpsk_ring[idx] = raw;
			g_irq_dpsk_sym[idx] = (u16)sym;
			g_irq_dpsk_last_sym = (int)sym;

			if (g_irq_ghs_active) {
				u8 octet = 0;

				if (ecnt_ghs_stock_dpsk_rx_push(&g_irq_ghs_dpsk, raw,
								g_irq_ghs_mode,
								&octet)) {
					if (g_irq_ghs_phase == 1U &&
					    octet == GHS_GALF_OCTET) {
						g_irq_ghs_phase = 2U;
						g_irq_ghs_galf_idx = idx;
						g_irq_ghs_hdlc.galf_seen++;
						if (ecnt_ghs_hw_tx_dpsk_byte(hw,
									     GHS_HDLC_FLAG,
									     g_irq_ghs_tx_pg,
									     g_irq_ghs_sym_pg) == 0)
							g_irq_ghs_flag_tx++;
					} else if (g_irq_ghs_phase == 8U &&
						   octet == GHS_GALF_OCTET) {
						/* Stok GhsRFlag2: DSLAM C-GALF2(0x81) -> VDSL2 icin R-QUIETHS! */
						g_irq_ghs_galf2_seen++;
						if (g_irq_ghs_galf2_idx < 0)
							g_irq_ghs_galf2_idx = idx;
						if (g_irq_ghs_galf2_seen >= 2U) {
							g_irq_ghs_phase = 9U;
							ecnt_ghs_hw_tx_quiet(hw, 255U);
							if (g_irq_ghs_done_idx < 0)
								g_irq_ghs_done_idx = idx;
						}
					} else if (g_irq_ghs_phase >= 2U && g_irq_ghs_phase <= 8U) {
						int prc = ecnt_ghs_octet_hdlc_rx_push(&g_irq_ghs_hdlc,
									      octet);

						if (prc == 1) {
							u8 mcode = g_irq_ghs_hdlc.last_raw[0];

							if (g_irq_ghs_fcs_idx < 0)
								g_irq_ghs_fcs_idx = idx;

							if (g_irq_ghs_phase == 4U) {
								if ((mcode & 0x0fU) == GHS_ITU_MSG_CL &&
								    mcode != GHS_ITU_MSG_CL &&
								    g_irq_ghs_ack2_len > 0U) {
									/* Cok segmentli CL ara segmenti -> ACK(2) gonder */
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_ack2_buf,
									       g_irq_ghs_ack2_len);
									g_irq_ghs_tx_len = g_irq_ghs_ack2_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_ack2_tx++;
									g_irq_ghs_phase = 3U;
								} else if ((mcode == GHS_ITU_MSG_CL ||
									    mcode == GHS_ITU_MSG_REQ_MR) &&
									   g_irq_ghs_mr_len > 0U) {
									/* Tam CL alindi -> MR(01 02) ile DSLAM MS iste! */
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_mr_buf,
									       g_irq_ghs_mr_len);
									g_irq_ghs_tx_len = g_irq_ghs_mr_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_mr_tx++;
									g_irq_ghs_phase = 5U;
								} else if (mcode == GHS_ITU_MSG_MS &&
									   g_irq_ghs_ack1_len > 0U) {
									/* DSLAM dogrudan MS gonderdi -> ACK(1) */
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_ack1_buf,
									       g_irq_ghs_ack1_len);
									g_irq_ghs_tx_len = g_irq_ghs_ack1_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_ack1_tx++;
									g_irq_ghs_phase = 7U;
								}
							} else if (g_irq_ghs_phase == 6U) {
								if ((mcode & 0x0fU) == GHS_ITU_MSG_MS &&
								    mcode != GHS_ITU_MSG_MS &&
								    g_irq_ghs_ack2_len > 0U) {
									/* Cok segmentli DSLAM MS ara segmenti -> ACK(2) */
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_ack2_buf,
									       g_irq_ghs_ack2_len);
									g_irq_ghs_tx_len = g_irq_ghs_ack2_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_ack2_tx++;
									g_irq_ghs_phase = 5U;
								} else if (mcode == GHS_ITU_MSG_MS &&
									   g_irq_ghs_ack1_len > 0U) {
									/* DSLAM kesin VDSL2 MS alindi -> ACK(1) -> R-FLAG2! */
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_ack1_buf,
									       g_irq_ghs_ack1_len);
									g_irq_ghs_tx_len = g_irq_ghs_ack1_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_ack1_tx++;
									g_irq_ghs_phase = 7U;
								} else if (mcode == GHS_ITU_MSG_REQ_MR &&
									   g_irq_ghs_mr_len > 0U) {
									memcpy(g_irq_ghs_tx_buf, g_irq_ghs_mr_buf,
									       g_irq_ghs_mr_len);
									g_irq_ghs_tx_len = g_irq_ghs_mr_len;
									g_irq_ghs_tx_pos = 0U;
									g_irq_ghs_mr_tx++;
									g_irq_ghs_phase = 5U;
								} else if (mcode == GHS_ITU_MSG_NAK_EF ||
									   mcode == GHS_ITU_MSG_NAK_NS ||
									   mcode == GHS_ITU_MSG_NAK_CD) {
									if (g_irq_ghs_done_idx < 0)
										g_irq_ghs_done_idx = idx;
								}
							}
						}
						/* Stok GhsRFlag1+0x98: >= 4 C-FLAG1 (0x7e) gorulunce CLR gonder! */
						if (g_irq_ghs_phase == 2U &&
						    g_irq_ghs_hdlc.flags_seen >= 4U &&
						    g_irq_ghs_tx_len > 0U)
							g_irq_ghs_phase = 3U;
					}
				}
				/* M29 TX besleyici: ph=3(CLR/ACK2)->4, ph=5(MR/ACK2)->6, ph=7(ACK1)->8(R-FLAG2) */
				if (g_irq_ghs_phase == 3U || g_irq_ghs_phase == 5U ||
				    g_irq_ghs_phase == 7U) {
					if (g_irq_ghs_tx_pos < g_irq_ghs_tx_len) {
						if (ecnt_ghs_hw_tx_dpsk_byte(hw,
									     g_irq_ghs_tx_buf[g_irq_ghs_tx_pos],
									     g_irq_ghs_tx_pg,
									     g_irq_ghs_sym_pg) == 0)
							g_irq_ghs_tx_pos++;
					} else {
						g_irq_ghs_phase = g_irq_ghs_phase + 1U;
					}
				}
				if ((g_irq_ghs_phase == 2U || g_irq_ghs_phase == 4U ||
				     g_irq_ghs_phase == 6U || g_irq_ghs_phase == 8U) &&
				    ecnt_ghs_hw_tx_dpsk_byte(hw, GHS_HDLC_FLAG,
							     g_irq_ghs_tx_pg,
							     g_irq_ghs_sym_pg) == 0)
					g_irq_ghs_flag_tx++;
			}

			if (idx + 1 == (int)ECNT_IRQ_DPSK_CAP ||
			    (g_irq_ghs_done_idx >= 0 &&
		     idx >= g_irq_ghs_done_idx + (g_irq_ghs_fast_handoff ? 32 : 512))) {
				g_irq_dpsk_armed = false;
				g_irq_ghs_active = false;
				WRITE_ONCE(g_dmt_kick_on, false);
				ecnt_hal_set_int_mask_all(hw, false);
				ecnt_irq_disable_once(irq);
				pr_info("econet_dmt_open: DPSK_DEDUP DOLDU (%d benzersiz sembol, last=%u, fcs_ok=%u)\n",
					idx + 1, sym, g_irq_ghs_hdlc.fcs_ok_count);
			}
		} else {
			g_irq_dpsk_armed = false;
			g_irq_ghs_active = false;
		}
	}
	atomic_set(&g_irq_last_sts, (int)sts);
	if (atomic_read(&g_irq_first_sym) < 0)
		atomic_set(&g_irq_first_sym, (int)sym);
	atomic_set(&g_irq_last_sym, (int)sym);

	/* Stok AdslInterrupt 0x0004 read-to-clear kullanir; eski testler icin WC korunur */
	if (!g_irq_use_stock_ack)
		iowrite8(1, hw->dmt_base + ECNT_DMT_SYS_INT_WC);
	atomic_inc(&g_pending_irqs);
	wake_up_interruptible(&g_dmtd_wq);

	if (cnt == 1)
		pr_info("econet_dmt_open: ILK IRQ=%d ACKed (sts=0x%02x, sym=%u, stock_ack=%d)\n",
			irq, sts & 0xff, sym, g_irq_use_stock_ack);
	/* Olcum freni (varsayilan 200; DPSK_DEDUP veya VDSL_SOC acikken 4*CAP siniri) */
	if (atomic_read(&g_irq_disabled_state) == 0 &&
	    cnt >= (g_irq_dpsk_armed ? (int)(ECNT_IRQ_DPSK_CAP * 4U) :
		    ((g_irq_vdsl_watch_mode || g_irq_vdsl_soc_armed) ?
		     (g_irq_vdsl_watch_mode ? 60000 : (int)(ECNT_VDSL_SOC_CAP * 4U)) : g_irq_limit))) {
		g_irq_dpsk_armed = false;
		g_irq_vdsl_soc_armed = false;
		g_irq_ghs_active = false;
		WRITE_ONCE(g_dmt_kick_on, false);
		ecnt_hal_set_int_mask_all(hw, false); /* 1 = mask/kapali */
		ecnt_irq_disable_once(irq);
		pr_info("econet_dmt_open: IRQ=%d olcum freni (count=%d, sym=%d->%d)\n",
			irq, cnt, atomic_read(&g_irq_first_sym), (int)sym);
	}
	return IRQ_HANDLED;
}

static int ecnt_dmt_open_diff_dump_show(struct seq_file *m, void *v)
{
	u32 off;

	seq_puts(m, "[SYS 0x0000..0x0058]\n");
	for (off = 0x0000; off <= 0x0058; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[AFE 0x0800..0x0824]\n");
	for (off = 0x0800; off <= 0x0824; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[DIAG 0x0c00..0x0c50]\n");
	for (off = 0x0c00; off <= 0x0c50; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[QAM 0x0400..0x0434]\n");
	for (off = 0x0400; off <= 0x0434; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[SYMGEN 0x0500..0x0520]\n");
	for (off = 0x0500; off <= 0x0520; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[TXFLTR 0x0880..0x089c]\n");
	for (off = 0x0880; off <= 0x089c; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));

	seq_puts(m, "[TX_BAND 0x0e00..0x0e08, 0x0e44]\n");
	for (off = 0x0e00; off <= 0x0e08; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off,
			   ioread32(g_hw.dmt_base + off));
	seq_printf(m, "  0x0e44: 0x%08x\n", ioread32(g_hw.dmt_base + 0x0e44));
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_diff_dump);

static int ecnt_dmt_open_ghs_capture_show(struct seq_file *m, void *v)
{
	size_t i;

	if (!g_ghs_cap_valid) {
		seq_puts(m, "no_capture\n");
		return 0;
	}
	seq_printf(m, "=== GHS LIVE CAPTURE M6.1 (tones=%u/%u/%u, sym=0x%08x->0x%08x->0x%08x, feq_0a4c=0x%08x) ===\n",
		   g_ghs_cap_tones[0], g_ghs_cap_tones[1], g_ghs_cap_tones[2],
		   g_ghs_cap_sym_before, g_ghs_cap_sym_mid,
		   g_ghs_cap_sym_after, g_ghs_cap_feq4c);
	seq_puts(m, "[DIAG_RAM FAZ-A (DIAG_MODE=3, DPSK=0) 0..63]\n");
	{
		struct ecnt_ghs_tone_peak top3[3];

		ecnt_diag_find_top_tones(g_ghs_cap_ram_mode3,
					 ECNT_GHS_CAPTURE_SAMPLES, top3);
		seq_printf(m, "  top3_tones: #%u=0x%08x #%u=0x%08x #%u=0x%08x\n",
			   top3[0].idx, top3[0].energy,
			   top3[1].idx, top3[1].energy,
			   top3[2].idx, top3[2].energy);
	}
	for (i = 0; i < ECNT_GHS_CAPTURE_SAMPLES; i += 4)
		seq_printf(m, "  [%2zu..%2zu]: 0x%08x 0x%08x 0x%08x 0x%08x\n",
			   i, i + 3, g_ghs_cap_ram_mode3[i],
			   g_ghs_cap_ram_mode3[i + 1],
			   g_ghs_cap_ram_mode3[i + 2],
			   g_ghs_cap_ram_mode3[i + 3]);
	seq_puts(m, "[DPSK TRACE FAZ-B (DIAG_MODE=0, DPSK=1, 64 ornek x 4ms)]\n");
	{
		struct ecnt_ghs_dpsk_dec d1, d0;
		struct ecnt_ghs_hdlc_rx h1, h0;
		struct ecnt_ghs_frame rx1, rx0;
		u8 b1 = 0, b0 = 0;

		ecnt_ghs_dpsk_dec_init(&d1);
		ecnt_ghs_dpsk_dec_init(&d0);
		ecnt_ghs_hdlc_rx_init(&h1);
		ecnt_ghs_hdlc_rx_init(&h0);
		seq_puts(m, "  decoded_m1: ");
		for (i = 0; i < ECNT_GHS_DPSK_SAMPLES; i++)
			if (ecnt_ghs_dpsk_dec_push(&d1, g_ghs_dpsk_trace[i].dpsk_raw, 1, &b1)) {
				seq_printf(m, "%u", b1);
				ecnt_ghs_hdlc_rx_push_bit(&h1, b1, &rx1);
			}
		seq_printf(m, " (flags=%u ok=%u bad_fcs=%u abort=%u)\n",
			   h1.flags_seen, h1.frames_ok, h1.frames_bad_fcs, h1.aborts);
		seq_puts(m, "  decoded_m0: ");
		for (i = 0; i < ECNT_GHS_DPSK_SAMPLES; i++)
			if (ecnt_ghs_dpsk_dec_push(&d0, g_ghs_dpsk_trace[i].dpsk_raw, 0, &b0)) {
				seq_printf(m, "%u", b0);
				ecnt_ghs_hdlc_rx_push_bit(&h0, b0, &rx0);
			}
		seq_printf(m, " (flags=%u ok=%u bad_fcs=%u abort=%u)\n",
			   h0.flags_seen, h0.frames_ok, h0.frames_bad_fcs, h0.aborts);
	}
	for (i = 0; i < ECNT_GHS_DPSK_SAMPLES; i++) {
		const struct ecnt_ghs_rx_sample *s = &g_ghs_dpsk_trace[i];

		seq_printf(m, "  #%02zu sym=0x%08x dpsk=0x%02x(m1=%u,m0=%u) sig=0x%08x st=%u seg=%u rvb=0x%08x\n",
			   i, s->sym, s->dpsk_raw, s->dpsk_raw & 0x7U,
			   (s->dpsk_raw >> 3) & 0x7U, s->sig_detect,
			   s->st_ind, s->seg_sync, s->rvb_sync32);
	}
	seq_puts(m, "[DIAG 0x0c00..0x0c54]\n");
	for (i = 0; i < ARRAY_SIZE(g_ghs_cap_diag); i++)
		seq_printf(m, "  0x%04zx: 0x%08x\n", 0x0c00 + i * 4, g_ghs_cap_diag[i]);
	seq_puts(m, "[DIAG_RAM FAZ-B (DIAG_MODE=0, DPSK=1) 0..63]\n");
	for (i = 0; i < ECNT_GHS_CAPTURE_SAMPLES; i += 4)
		seq_printf(m, "  [%2zu..%2zu]: 0x%08x 0x%08x 0x%08x 0x%08x\n",
			   i, i + 3, g_ghs_cap_ram[i], g_ghs_cap_ram[i + 1],
			   g_ghs_cap_ram[i + 2], g_ghs_cap_ram[i + 3]);
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_ghs_capture);

static int ecnt_run_ghs_live_capture(u16 t0, u16 t1, u16 t2)
{
	struct ecnt_ghs_frame f = { .msg_type = GHS_MSG_CLR,
				    .revision = GHS_STD_ID_REVISION,
				    .caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS };
	size_t wlen = 0, i;
	u16 fb = 0, fa = 0;
	u8 sf = 0;
	int rc;

	/* Faz A: DIAG_MODE=3 (R-TONES-REQ), DPSK=0 iken DIAG_RAM yakala */
	rc = ecnt_ghs_hw_init_tones(&g_hw, t0, t1, t2);
	if (rc)
		return rc;
	ecnt_hal_clear_isr(&g_hw, 0xff);
	ecnt_hal_set_int_mask_all(&g_hw, true);
	g_ghs_cap_sym_before = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT);
	msleep(200);
	rc = ecnt_ghs_hw_capture_diag(&g_hw, g_ghs_cap_ram_mode3,
				      ECNT_GHS_CAPTURE_SAMPLES);
	if (rc)
		return rc;
	g_ghs_cap_sym_mid = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT);

	/* Faz B: DIAG_MODE=0, DPSK=1 ile TX + 64 ornekli DPSK zaman serisi */
	rc = ecnt_ghs_hw_enable_dpsk_rx(&g_hw, true);
	if (rc)
		return rc;
	rc = ecnt_ghs_hw_tx_frame(&g_hw, &f, &wlen, &fb, &fa, &sf);
	if (rc)
		return rc;
	for (i = 0; i < ECNT_GHS_DPSK_SAMPLES; i++) {
		msleep(4);
		ecnt_ghs_hw_sample_rx(&g_hw, &g_ghs_dpsk_trace[i]);
	}
	g_ghs_cap_sym_after = ioread32(g_hw.dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT);
	g_ghs_cap_feq4c = ioread32(g_hw.dmt_base + 0x0a4c);
	for (i = 0; i < ARRAY_SIZE(g_ghs_cap_diag); i++)
		g_ghs_cap_diag[i] = ioread32(g_hw.dmt_base + 0x0c00 + i * 4);
	rc = ecnt_ghs_hw_capture_diag(&g_hw, g_ghs_cap_ram, ECNT_GHS_CAPTURE_SAMPLES);
	g_ghs_cap_tones[0] = t0;
	g_ghs_cap_tones[1] = t1;
	g_ghs_cap_tones[2] = t2;
	g_ghs_cap_valid = (rc == 0);
	pr_info("econet_dmt_open: GHS_LIVE_M61(%u/%u/%u) rc=%d len=%zu sf=%u feq4c=0x%08x\n",
		t0, t1, t2, rc, wlen, sf, g_ghs_cap_feq4c);
	return rc;
}

static int ecnt_dmt_open_vdsl_blocks_show(struct seq_file *m, void *v)
{
	struct ecnt_vdsl_blocks_snap b;

	ecnt_vdsl_hw_read_blocks(&g_hw, &b);
	seq_puts(m, "=== VDSL2 Alt Blok Durumlari (M4.4, SALT OKUNUR) ===\n");
	seq_puts(m, "[TxTPSTC @ 0x1f900f00]\n");
	seq_printf(m, "  CTRL        (+0x0f00): 0x%08x\n", b.txtpstc_ctrl);
	seq_printf(m, "  PTM_NORM    (+0x0f24): %u\n", b.txtpstc_ptm_norm);
	seq_printf(m, "  PTM_ERR     (+0x0f28): %u\n", b.txtpstc_ptm_err);
	seq_printf(m, "  ATM_CELL    (+0x0f2c): 0x%08x\n", b.txtpstc_atm_cell);
	seq_puts(m, "[RxTPSTC @ 0x1f901080]\n");
	seq_printf(m, "  MODE        (+0x1080): 0x%08x\n", b.rxtpstc_mode);
	seq_printf(m, "  STATE       (+0x1088): 0x%08x\n", b.rxtpstc_state);
	seq_puts(m, "[FEQ @ 0x1f900a00]\n");
	seq_printf(m, "  TRAIN_PAT_W (+0x0a08): 0x%08x  (pat=%u)\n",
		   b.feq_train_pat_w, b.feq_train_pat_w & 0xff);
	seq_printf(m, "  OP_MODES_W  (+0x0a0c): 0x%08x  (st_d=%u, st_p=%u, it_d=%u, it_p=%u)\n",
		   b.feq_op_modes_w,
		   (b.feq_op_modes_w >> 24) & 0xff,
		   (b.feq_op_modes_w >> 16) & 0xff,
		   (b.feq_op_modes_w >> 8) & 0xff,
		   b.feq_op_modes_w & 0xff);
	seq_puts(m, "[TEQ @ 0x1f900900]\n");
	seq_printf(m, "  RATIO_CHDLY (+0x0904): 0x%08x  (ratio=%u, chdly_off=%u)\n",
		   b.teq_ratio_chdly_w,
		   (b.teq_ratio_chdly_w >> 24) & 0xff,
		   b.teq_ratio_chdly_w & 0xffff);
	seq_printf(m, "  PEAK_TAP_W  (+0x0920): 0x%08x  (peak_tap=%u)\n",
		   b.teq_peak_tap_w, (b.teq_peak_tap_w >> 8) & 0xff);
	seq_printf(m, "  REAL_CHDLY  (+0x0944): 0x%08x\n", b.teq_real_chdly_idx);
	seq_printf(m, "  CHDLY_FSM_W (+0x0948): 0x%08x  (fsm=%u)\n",
		   b.teq_chdly_fsm_w, (b.teq_chdly_fsm_w >> 8) & 0xff);
	seq_printf(m, "  OUT_MAX_VAL (+0x0958): 0x%08x\n", b.teq_out_max_val);
	seq_printf(m, "[GDMA @ 0x%08lx] valid=%d\n", ECNT_GDMA_PHYS_BASE, b.gdma_valid);
	if (b.gdma_valid) {
		seq_printf(m, "  DONE_INT    (+0x0204): 0x%08x\n", b.gdma_done_int);
		seq_printf(m, "  FIN_STS     (+0x02a8): 0x%08x\n", b.gdma_fin_sts);
	}
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_vdsl_blocks);

static int ecnt_dmt_open_rx_pipeline_show(struct seq_file *m, void *v)
{
	u32 off;

	seq_puts(m, "=== M7.4 RX Veri Yolu Teshisi (AFE -> RXFLTR -> AGC -> FFT -> TEQ -> FEQ -> DIAG) ===\n");
	seq_printf(m, "  AFE_MAX_VAL   (+0x0808): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AFE_CLK_CFG));
	seq_printf(m, "  AFE_FIFO_CFG  (+0x0804): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AFE_FIFO_CFG));
	seq_printf(m, "  AFE_PATH_EN   (+0x080c): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AFE_PATH_EN));
	seq_printf(m, "  RXFLTR_CTRL   (+0x08c0): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_CTRL_W));
	seq_printf(m, "  RXFLTR_GAIN   (+0x08c4): 0x%08x (gain=0x%04x)\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_GAIN_W),
		   ioread16(g_hw.dmt_base + ECNT_DMT_RXFLTR_GAIN_W + 2));
	seq_printf(m, "  RXFLTR_CLIP   (+0x08d4): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_CLIP_CNT));
	seq_printf(m, "  RXFLTR_OVFL   (+0x08d8): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_RXFLTR_OVFL_CNT));
	seq_printf(m, "  AGC_CTRL      (+0x07c0): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AGC_BASE_W));
	seq_printf(m, "  AGC_CLIP      (+0x07c4): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AGC_CLIP_W));
	seq_printf(m, "  AGC_RX_PWR    (+0x07c8): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_AGC_RX_PWR));
	seq_printf(m, "  TEQ_CTRL      (+0x0900): 0x%08x\n",
		   ioread32(g_hw.dmt_base + 0x0900));
	seq_printf(m, "  TEQ_RST_W     (+0x0908): 0x%08x\n",
		   ioread32(g_hw.dmt_base + 0x0908));
	seq_printf(m, "  TEQ_DVGA_GAIN (+0x092c): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_TEQ_DVGA_GAIN_W));
	seq_printf(m, "  TEQ_OUT_MAX   (+0x0958): 0x%08x\n",
		   ioread32(g_hw.dmt_base + ECNT_DMT_TEQ_OUT_MAX_VAL));
	seq_puts(m, "[IFFT/FFT 0x0580..0x05b0]\n");
	for (off = 0x0580; off <= 0x05b0; off += 4)
		seq_printf(m, "  0x%04x: 0x%08x\n", off, ioread32(g_hw.dmt_base + off));
	seq_puts(m, "[AFE_BRIDGE 0x1400..0x14e0]\n");
	for (off = 0; off < 15; off++)
		seq_printf(m, "  slot[%2u]: 0x%08x\n", off,
			   ecnt_hal_read_afe_bridge(&g_hw, (u8)off));
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_rx_pipeline);

static void ecnt_dump_hdlc_line(struct seq_file *m, const char *label,
				int n, u8 mode, bool maj8)
{
	struct ecnt_ghs_dpsk_dec dec;
	struct ecnt_ghs_hdlc_rx hdlc;
	struct ecnt_ghs_frame f, ok_f;
	bool got_ok = false;
	int i, emitted = 0;

	ecnt_ghs_dpsk_dec_init(&dec);
	ecnt_ghs_hdlc_rx_init(&hdlc);
	memset(&ok_f, 0, sizeof(ok_f));

	seq_printf(m, "  %s: ", label);
	for (i = 0; i < n; i++) {
		u8 raw = g_irq_dpsk_ring[i];
		u8 bit = 0;
		bool ready = false;

		if (maj8) {
			ready = ecnt_ghs_dpsk_dec_push(&dec, raw, mode, &bit);
		} else {
			u8 sym3 = (mode == 1U) ? (raw & 0x07U) : ((raw >> 3) & 0x07U);

			bit = ecnt_ghs_dpsk_sym_to_bit(sym3);
			ready = true;
		}
		if (!ready)
			continue;
		if (emitted < 256)
			seq_printf(m, "%u", bit);
		emitted++;
		if (ecnt_ghs_hdlc_rx_push_bit(&hdlc, bit, &f) == 1 && !got_ok) {
			ok_f = f;
			got_ok = true;
		}
	}
	seq_printf(m, "\n    stats(bits=%d): flags=%u fcs_ok=%u proto_ok=%u bad_fcs=%u abort=%u\n",
		   emitted, hdlc.flags_seen, hdlc.fcs_ok_count, hdlc.frames_ok,
		   hdlc.frames_bad_fcs, hdlc.aborts);
	if (hdlc.last_raw_len > 0) {
		size_t k;

		seq_printf(m, "    LAST_RAW(len=%zu, fcs_ok=%d, rem=0x%04x):",
			   hdlc.last_raw_len, hdlc.last_fcs_ok, hdlc.last_fcs_val);
		for (k = 0; k < hdlc.last_raw_len && k < 32; k++)
			seq_printf(m, " %02x", hdlc.last_raw[k]);
		seq_puts(m, "\n");
	}
	if (got_ok)
		seq_printf(m, "    FIRST_OK_FRAME: msg=0x%02x rev=0x%02x caps=0x%02x plen=%u\n",
			   ok_f.msg_type, ok_f.revision, ok_f.caps,
			   ok_f.payload_len);
}

static void ecnt_dump_stock_dpsk_line(struct seq_file *m, const char *label,
				      int n, u8 mode, u8 sync_byte)
{
	struct ecnt_ghs_stock_dpsk_rx drx;
	struct ecnt_ghs_octet_hdlc_rx *hdlc;
	u8 octet = 0, preview[32];
	size_t pcnt = 0, k;
	int i;

	hdlc = kzalloc(sizeof(*hdlc), GFP_KERNEL);
	if (!hdlc)
		return;

	ecnt_ghs_stock_dpsk_rx_init(&drx, sync_byte);
	ecnt_ghs_octet_hdlc_rx_init(hdlc);
	for (i = 0; i < n; i++) {
		if (ecnt_ghs_stock_dpsk_rx_push(&drx, g_irq_dpsk_ring[i],
						mode, &octet)) {
			if (pcnt < sizeof(preview))
				preview[pcnt++] = octet;
			ecnt_ghs_octet_hdlc_rx_push(hdlc, octet);
		}
	}
	seq_printf(m, "  %s(sync=0x%02x): edges=%u bytes=%u galf=%u flags=%u fcs_ok=%u bad_fcs=%u",
		   label, sync_byte, drx.edges_locked, drx.bytes_out,
		   hdlc->galf_seen, hdlc->flags_seen, hdlc->fcs_ok_count,
		   hdlc->frames_bad_fcs);
	if (pcnt > 0) {
		seq_puts(m, " head=");
		for (k = 0; k < pcnt && k < 16U; k++)
			seq_printf(m, "%02x%s", preview[k],
				   (k + 1U < pcnt && k + 1U < 16U) ? " " : "");
	}
	seq_puts(m, "\n");
	if (hdlc->ok_count > 0) {
		u8 fi;

		for (fi = 0; fi < hdlc->ok_count && fi < GHS_OCTET_MAX_OK_FRAMES; fi++) {
			seq_printf(m, "    OK_FRAME[%u](len=%zu):", fi, hdlc->ok_lens[fi]);
			for (k = 0; k < hdlc->ok_lens[fi]; k++)
				seq_printf(m, " %02x", hdlc->ok_frames[fi][k]);
			seq_puts(m, "\n");
		}
	} else if (hdlc->last_raw_len > 0) {
		seq_printf(m, "    LAST_OCTET_RAW(len=%zu, fcs_ok=%d, rem=0x%04x):",
			   hdlc->last_raw_len, hdlc->last_fcs_ok, hdlc->last_fcs_val);
		for (k = 0; k < hdlc->last_raw_len && k < 32U; k++)
			seq_printf(m, " %02x", hdlc->last_raw[k]);
		seq_puts(m, "\n");
	}
	kfree(hdlc);
}

static int ecnt_dmt_open_dpsk_stream_show(struct seq_file *m, void *v)
{
	int n = atomic_read(&g_irq_dpsk_count);
	int i, nz = 0, dump_lim;
	u8 seen[64];
	int uniq = 0;

	if (n > (int)ECNT_IRQ_DPSK_CAP)
		n = (int)ECNT_IRQ_DPSK_CAP;
	memset(seen, 0, sizeof(seen));
	for (i = 0; i < n; i++) {
		u8 b = g_irq_dpsk_ring[i];

		if (b != 0)
			nz++;
		if (!seen[b & 0x3f]) {
			seen[b & 0x3f] = 1;
			uniq++;
		}
	}

	seq_printf(m, "=== M9.2/M24 IRQ-19 DPSK STREAM (samples=%d/%u, drops=%d, armed=%d, nz=%d, uniq=%d, sym=%u->%u) ===\n",
		   n, ECNT_IRQ_DPSK_CAP, atomic_read(&g_irq_dpsk_drops),
		   g_irq_dpsk_armed, nz, uniq,
		   n > 0 ? g_irq_dpsk_sym[0] : 0,
		   n > 0 ? g_irq_dpsk_sym[n - 1] : 0);
	if (g_irq_ghs_phase > 0U || g_irq_ghs_dpsk.bytes_out > 0U ||
	    g_irq_ghs_hdlc.fcs_ok_count > 0U) {
		size_t k;

		seq_printf(m, "  RT_GHS: phase=%u mode=%u edges=%u bytes=%u galf=%u(idx=%d) galf2=%u(idx=%d) flag_tx=%u mr=%u ack1=%u ack2=%u flags=%u fcs_ok=%u(idx=%d) bad_fcs=%u\n",
			   g_irq_ghs_phase, g_irq_ghs_mode,
			   g_irq_ghs_dpsk.edges_locked, g_irq_ghs_dpsk.bytes_out,
			   g_irq_ghs_hdlc.galf_seen, g_irq_ghs_galf_idx,
			   g_irq_ghs_galf2_seen, g_irq_ghs_galf2_idx,
			   g_irq_ghs_flag_tx, g_irq_ghs_mr_tx, g_irq_ghs_ack1_tx, g_irq_ghs_ack2_tx,
			   g_irq_ghs_hdlc.flags_seen,
			   g_irq_ghs_hdlc.fcs_ok_count, g_irq_ghs_fcs_idx,
			   g_irq_ghs_hdlc.frames_bad_fcs);
		{
			u8 fi;

			for (fi = 0; fi < g_irq_ghs_hdlc.ok_count && fi < GHS_OCTET_MAX_OK_FRAMES; fi++) {
				struct ecnt_ghs_itu_info info;
				const u8 *fp = g_irq_ghs_hdlc.ok_frames[fi];
				size_t flen = g_irq_ghs_hdlc.ok_lens[fi];

				seq_printf(m, "    RT_OK_FRAME[%u](len=%zu):", fi, flen);
				for (k = 0; k < flen; k++)
					seq_printf(m, " %02x", fp[k]);
				seq_puts(m, "\n");
				if (ecnt_ghs_parse_itu_frame(fp, flen, &info) == 0) {
					seq_printf(m, "      ITU: msg=0x%02x(%s) rev=%u vdsl2=%d",
						   info.msg_code,
						   ecnt_ghs_itu_msg_name(info.msg_code),
						   info.revision, info.has_vdsl2);
					if (info.has_vendor) {
						seq_printf(m, " vendor=%02x%02x:'%c%c%c%c':%02x%02x",
							   info.vendor_id[0], info.vendor_id[1],
							   (info.vendor_id[2] >= 32 && info.vendor_id[2] < 127) ? info.vendor_id[2] : '.',
							   (info.vendor_id[3] >= 32 && info.vendor_id[3] < 127) ? info.vendor_id[3] : '.',
							   (info.vendor_id[4] >= 32 && info.vendor_id[4] < 127) ? info.vendor_id[4] : '.',
							   (info.vendor_id[5] >= 32 && info.vendor_id[5] < 127) ? info.vendor_id[5] : '.',
							   info.vendor_id[6], info.vendor_id[7]);
					}
					seq_puts(m, "\n");
				}
			}
		}
	}
	if (n == 0)
		return 0;

	seq_puts(m, "  sym_seq:");
	for (i = 0; i < n && i < 16; i++)
		seq_printf(m, " %u", g_irq_dpsk_sym[i]);
	seq_puts(m, "\n");

	/* M24: Stok GhsDpskRx + ITU-T G.994.1 byte-stuffed HDLC analizi */
	ecnt_dump_stock_dpsk_line(m, "stock_m0", n, 0, GHS_GALF_OCTET);
	ecnt_dump_stock_dpsk_line(m, "stock_m0", n, 0, GHS_HDLC_FLAG);
	ecnt_dump_stock_dpsk_line(m, "stock_m1", n, 1, GHS_GALF_OCTET);
	ecnt_dump_stock_dpsk_line(m, "stock_m1", n, 1, GHS_HDLC_FLAG);

	ecnt_dump_hdlc_line(m, "maj8_m1", n, 1, true);
	ecnt_dump_hdlc_line(m, "maj8_m0", n, 0, true);
	ecnt_dump_hdlc_line(m, "raw1_m1", n, 1, false);
	ecnt_dump_hdlc_line(m, "raw1_m0", n, 0, false);
	/* M16.4: k=1,2,4,8 ve her fazda (0..k-1) gercek HDLC + CRC-16 + 0x7e/0x81 taramasi */
	{
		static const u8 ks[] = { 1, 2, 4, 8 };
		size_t ki;
		u8 mode;

		for (mode = 1; ; mode--) {
			for (ki = 0; ki < ARRAY_SIZE(ks); ki++) {
				u8 k = ks[ki], ph;

				for (ph = 0; ph < k; ph++) {
					struct ecnt_ghs_hdlc_rx hdlc;
					struct ecnt_ghs_frame rx;
					u8 win = 0;
					u32 c7e = 0, c81 = 0, bits = 0;
					int p;

					ecnt_ghs_hdlc_rx_init(&hdlc);
					for (p = ph; p + k <= n; p += k) {
						u8 ones = 0, j, b;

						for (j = 0; j < k; j++) {
							u8 raw = g_irq_dpsk_ring[p + j];
							u8 s3 = mode ? (raw & 7U) : ((raw >> 3) & 7U);

							ones += ecnt_ghs_dpsk_sym_to_bit(s3);
						}
						b = (ones * 2 > k) ? 1U : ((ones * 2 == k) ? ((win >> 7) & 1U) : 0U);
						win = (u8)((win >> 1) | (b << 7));
						bits++;
						if (bits >= 8) {
							if (win == 0x7eU)
								c7e++;
							if (win == 0x81U)
								c81++;
						}
						ecnt_ghs_hdlc_rx_push_bit(&hdlc, b, &rx);
					}
					if (hdlc.fcs_ok_count || hdlc.frames_ok ||
					    c7e >= 3 || c81 >= 5)
						seq_printf(m, "  scan m%u k=%u ph=%u: bits=%u 7e=%u 81=%u fl=%u fcs_ok=%u proto_ok=%u bad=%u ab=%u\n",
							   mode, k, ph, bits, c7e, c81,
							   hdlc.flags_seen, hdlc.fcs_ok_count,
							   hdlc.frames_ok, hdlc.frames_bad_fcs,
							   hdlc.aborts);
				}
			}
			if (mode == 0)
				break;
		}
	}

	dump_lim = (n > 2048) ? 2048 : n;
	seq_printf(m, "  [raw bytes (hex, 0..%d of %d)]\n  ", dump_lim - 1, n);
	for (i = 0; i < dump_lim; i++) {
		seq_printf(m, "%02x%s", g_irq_dpsk_ring[i],
			   ((i + 1) % 32 == 0) ? "\n  " : " ");
	}
	seq_puts(m, "\n");
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ecnt_dmt_open_dpsk_stream);

static void ecnt_dmt_open_debugfs_init(void)
{
	g_dbg_dir = debugfs_create_dir("econet_dmt_open", NULL);
	if (IS_ERR_OR_NULL(g_dbg_dir))
		return;
	debugfs_create_file("regs", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_regs_fops);
	debugfs_create_file("afe_bridge", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_afe_bridge_fops);
	debugfs_create_file("diff_dump", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_diff_dump_fops);
	debugfs_create_file("vdsl_blocks", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_vdsl_blocks_fops);
	debugfs_create_file("rx_pipeline", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_rx_pipeline_fops);
	debugfs_create_file("ghs_selftest", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_ghs_selftest_fops);
	debugfs_create_file("vdsl2_selftest", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_vdsl2_selftest_fops);
	debugfs_create_file("ghs_capture", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_ghs_capture_fops);
	debugfs_create_file("dpsk_stream", 0444, g_dbg_dir, NULL,
			    &ecnt_dmt_open_dpsk_stream_fops);
	debugfs_create_file("m2_cmd", 0200, g_dbg_dir, NULL,
			    &ecnt_dmt_open_m2_cmd_fops);
}

static int ecnt_dmt_open_probe(struct platform_device *pdev)
{
	int irq, ret;

	dev_info(&pdev->dev, "EN751221 acik kaynak DMT platform probe (mode=%s)\n",
		 allow_hw_write ? "M2-RW" : "M1-RO");

	if (!allow_hw_write)
		return 0;

	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;

	g_irq_num = irq;
	atomic_set(&g_irq_count, 0);
	atomic_set(&g_irq_disabled_state, 0);
	if (g_hw.dmt_base) {
		(void)ioread32(g_hw.dmt_base + 0x0004U);
		iowrite8(0x3fU, g_hw.dmt_base + 0x0057U);
		iowrite8(1U, g_hw.dmt_base + 0x0056U);
		(void)ioread32(g_hw.dmt_base + 0x0004U);
	}

	ret = devm_request_irq(&pdev->dev, irq, ecnt_dmt_open_irq,
			       0, "econet-dmt-open", &g_hw);
	if (ret) {
		g_irq_num = -1;
		dev_err(&pdev->dev, "IRQ %d istenemedi: %d\n", irq, ret);
		return ret;
	}
	dev_info(&pdev->dev, "M2 IRQ %d basariyla baglandi\n", irq);
	return 0;
}

static const struct of_device_id ecnt_dmt_open_of_match[] = {
	{ .compatible = "econet,en751221-dmt" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, ecnt_dmt_open_of_match);

static struct platform_driver ecnt_dmt_open_driver = {
	.probe = ecnt_dmt_open_probe,
	.driver = {
		.name = "econet-dmt-open",
		.of_match_table = ecnt_dmt_open_of_match,
	},
};

static int ecnt_dmtd_thread(void *data)
{
	while (!kthread_should_stop()) {
		int rc = wait_event_interruptible(
			g_dmtd_wq,
			atomic_read(&g_pending_irqs) > 0 || kthread_should_stop());
		int n;

		if (rc || kthread_should_stop())
			continue;

		n = atomic_xchg(&g_pending_irqs, 0);
		if (n > 0) {
			atomic_inc(&g_dmtd_wakeups);
			atomic_add(n, &g_dmtd_events);
		}
	}
	return 0;
}

static int __init ecnt_dmt_open_init(void)
{
	struct ecnt_dmt_snapshot s;
	int ret;

	ret = ecnt_hal_map(&g_hw, allow_hw_write);
	if (ret) {
		pr_err("econet_dmt_open: ioremap hatasi (%d)\n", ret);
		return ret;
	}

	g_dmtd_task = kthread_run(ecnt_dmtd_thread, &g_hw, "ecnt-dmtd");
	if (IS_ERR(g_dmtd_task)) {
		ret = PTR_ERR(g_dmtd_task);
		g_dmtd_task = NULL;
		ecnt_hal_unmap(&g_hw);
		return ret;
	}

	ecnt_vdsl_hw_init_gdma();
	hrtimer_setup(&g_dmt_kick_timer, ecnt_dmt_kick_fn, CLOCK_MONOTONIC,
		      HRTIMER_MODE_REL_PINNED);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	if (g_hw.allow_hw_write && g_hw.dmt_base) {
		(void)ioread32(g_hw.dmt_base + 0x0004U);
		iowrite8(0x3fU, g_hw.dmt_base + 0x0057U);
		iowrite8(1U, g_hw.dmt_base + 0x0056U);
		(void)ioread32(g_hw.dmt_base + 0x0004U);
	}
	if (use_dt) {
		ret = platform_driver_register(&ecnt_dmt_open_driver);
		if (ret) {
			ecnt_vdsl_hw_exit_gdma();
			kthread_stop(g_dmtd_task);
			g_dmtd_task = NULL;
			ecnt_hal_unmap(&g_hw);
			return ret;
		}
		g_dt_registered = true;
	}

	ecnt_dmt_open_debugfs_init();
	ecnt_compat_proc_init();
	ecnt_hal_read_snapshot(&g_hw, &s);
	pr_info("econet_dmt_open: yuklendi (mode=%s, dt=%d, SYS_VERSION=0x%08x)\n",
		allow_hw_write ? "M2-RW" : "M1-RO", g_dt_registered, s.sys_version);
	return 0;
}

static void __exit ecnt_dmt_open_exit(void)
{
	ecnt_dmt_kick_set(false);
	hrtimer_cancel(&g_dmt_kick_timer);
	ecnt_hal_set_int_mask_all(&g_hw, false);
	ecnt_compat_proc_exit();
	debugfs_remove_recursive(g_dbg_dir);
	ecnt_irq_enable_once(g_irq_num);
	if (g_dt_registered) {
		platform_driver_unregister(&ecnt_dmt_open_driver);
		g_dt_registered = false;
	}
	g_irq_num = -1;
	if (g_dmtd_task) {
		kthread_stop(g_dmtd_task);
		g_dmtd_task = NULL;
	}
	ecnt_vdsl_hw_exit_gdma();
	ecnt_hal_unmap(&g_hw);
	pr_info("econet_dmt_open: kaldirildi\n");
}

module_init(ecnt_dmt_open_init);
module_exit(ecnt_dmt_open_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kisisel Ar-Ge (EN751221 Open DMT Lab)");
MODULE_DESCRIPTION("EcoNet EN751221 acik kaynak DMT HAL + G.994.1 prototip (M1/M2)");
