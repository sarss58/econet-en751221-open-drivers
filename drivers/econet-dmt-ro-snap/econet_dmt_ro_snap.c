// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_ro_snap.c - Stok G.994.1 -> VDSL2 gecisi icin %100 salt okunur izleyici (v5)
 *
 * - Sifir iowrite* / writel* / writew* / writeb* (donanima tek bit yazmaz)
 * - Sifir EXPORT_SYMBOL / IRQ / DT / procfs
 * - 5 ms ornekleme (usleep_range), yalnizca config/durum degisiminde ring[512] kaydeder.
 * - Canli peak/sayac register'lari (0x0808, 0x1480, 0x0c18, 0x0c1c, 0x0c34, 0x0c3c)
 *   ring'i gereksiz doldurmamak icin yardimci alan olarak eklenir (c1c alt 28 biti haric).
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>
#include <linux/string.h>

#define RO_RING_SIZE	512

static const u32 g_watch_offs[] = {
	/* SYS 0x0014..0x0058 */
	0x0014, 0x0018, 0x001c, 0x0020, 0x0024, 0x0028, 0x002c,
	0x0030, 0x0034, 0x0038, 0x0044, 0x0050, 0x0054, 0x0058,
	/* QAM */
	0x0404, 0x0420, 0x0428,
	/* SYMGEN / PRBS */
	0x0500, 0x0504, 0x0518, 0x051c, 0x0520,
	/* FFT / IFFT bit-steal */
	0x0580, 0x0584, 0x05c0, 0x05c4,
	/* Window / AGC */
	0x0780, 0x0794, 0x07a0, 0x07a4, 0x07c0,
	/* AFE / TXFLTR / RXFLTR */
	0x0800, 0x0804, 0x080c, 0x083c, 0x0850, 0x0854, 0x0868, 0x0870,
	0x0880, 0x0888, 0x0898, 0x08c0, 0x08c4,
	/* TEQ */
	0x0900, 0x0908, 0x092c, 0x094c, 0x0950,
	/* FEQ (0x0a2c icerisinde 0x0a2e; 0x0a34..0x0a37; 0x0a78..0x0a7b) */
	0x0a00, 0x0a04, 0x0a08, 0x0a0c, 0x0a10,
	0x0a28, 0x0a2c, 0x0a34, 0x0a78,
	/* PLL (0x0ac0..0x0acb) */
	0x0ac0, 0x0ac4, 0x0ac8,
	/* DIAG (0x0c00 icerisinde 0x0c03; 0x0c08 icerisinde 0x0c0b; 0x0c38 icerisinde 0x0c39) */
	0x0c00, 0x0c08, 0x0c38, 0x0c40, 0x0c44,
	0x0c48, 0x0c4c, 0x0c50, 0x0c54,
	/* BAND: 0x0e3c duzeltildi -> 0x0e00, 0x0e44(0x0e46), 0x0e80, 0x0ec4(0x0ec6) */
	0x0e00, 0x0e44, 0x0e80, 0x0ec4,
	/* AFE_BRIDGE 0x1400..0x1570 (slot 0x08=0x1480 canli peak, aux olarak okunur) */
	0x1400, 0x1410, 0x1420, 0x1430, 0x1440, 0x1450, 0x1460, 0x1470,
	0x1490, 0x14a0, 0x14b0, 0x14c0, 0x14d0, 0x14e0, 0x14f0,
	0x1500, 0x1510, 0x1520, 0x1530, 0x1540, 0x1550, 0x1560, 0x1570,
};

#define RO_CAP_REGS	ARRAY_SIZE(g_watch_offs)

struct ro_snap_entry {
	unsigned long jiff;
	u32 vals[RO_CAP_REGS];
	/* Canli yardimci register'lar */
	u32 afe_0808;
	u32 br_1480;
	u32 diag_c18;
	u32 diag_c1c;
	u32 diag_c34;
	u32 diag_c3c;
	u32 tx_qam0;
	u32 tx_qam9;
	u32 tx_qam37;
	u32 tx_qam72;
	u32 tx_qam257;
};

static void __iomem *g_dmt;
static struct dentry *g_dir;
static struct task_struct *g_task;
static DEFINE_MUTEX(g_ring_lock);
static struct ro_snap_entry g_ring[RO_RING_SIZE];
static u32 g_count;
static u32 g_cur_vals[RO_CAP_REGS];
static u32 g_last_vals[RO_CAP_REGS];
static u32 g_last_c1c_lo;
static bool g_has_last;

static void capture_if_changed(bool force)
{
	u32 i, c1c, c1c_lo;
	bool diff = force || !g_has_last;

	mutex_lock(&g_ring_lock);
	for (i = 0; i < RO_CAP_REGS; i++) {
		g_cur_vals[i] = ioread32(g_dmt + g_watch_offs[i]);
		if (!diff && g_cur_vals[i] != g_last_vals[i])
			diff = true;
	}
	c1c = ioread32(g_dmt + 0x0c1c);
	c1c_lo = c1c & 0x0fffffffU; /* ust 4 bit donen sayac; BIT(3) FFTInterOverflow yakalanir */
	if (!diff && c1c_lo != g_last_c1c_lo)
		diff = true;

	if (!diff) {
		mutex_unlock(&g_ring_lock);
		return;
	}

	if (g_count < RO_RING_SIZE) {
		struct ro_snap_entry *e = &g_ring[g_count++];

		e->jiff = jiffies;
		memcpy(e->vals, g_cur_vals, sizeof(g_cur_vals));
		e->afe_0808  = ioread32(g_dmt + 0x0808);
		e->br_1480   = ioread32(g_dmt + 0x1480);
		e->diag_c18  = ioread32(g_dmt + 0x0c18);
		e->diag_c1c  = c1c;
		e->diag_c34  = ioread32(g_dmt + 0x0c34);
		e->diag_c3c  = ioread32(g_dmt + 0x0c3c);
		e->tx_qam0   = ioread32(g_dmt + 0xc000);
		e->tx_qam9   = ioread32(g_dmt + 0xc000 + 9 * 4);
		e->tx_qam37  = ioread32(g_dmt + 0xc000 + 37 * 4);
		e->tx_qam72  = ioread32(g_dmt + 0xc000 + 72 * 4);
		e->tx_qam257 = ioread32(g_dmt + 0xc000 + 257 * 4);
	}
	memcpy(g_last_vals, g_cur_vals, sizeof(g_last_vals));
	g_last_c1c_lo = c1c_lo;
	g_has_last = true;
	mutex_unlock(&g_ring_lock);
}

static int ro_watch_fn(void *data)
{
	capture_if_changed(true);
	while (!kthread_should_stop()) {
		usleep_range(4500, 5500);
		if (kthread_should_stop())
			break;
		capture_if_changed(false);
	}
	return 0;
}

static int ro_trace_show(struct seq_file *m, void *v)
{
	u32 i, j;

	mutex_lock(&g_ring_lock);
	seq_printf(m, "=== RO_SNAP v5 G.994.1 TRACE (events=%u/%u, regs=%zu, poll=5ms, HZ=%u) ===\n",
		   g_count, RO_RING_SIZE, RO_CAP_REGS, HZ);
	seq_puts(m, "OFFS:");
	for (j = 0; j < RO_CAP_REGS; j++)
		seq_printf(m, " %04x", g_watch_offs[j]);
	seq_puts(m, " | 0808 1480 c18 c1c c34 c3c q0 q9 q37 q72 q257\n");

	for (i = 0; i < g_count; i++) {
		const struct ro_snap_entry *e = &g_ring[i];
		unsigned long ms = jiffies_to_msecs(e->jiff - g_ring[0].jiff);

		seq_printf(m, "#%03u +%6lums:", i, ms);
		for (j = 0; j < RO_CAP_REGS; j++) {
			if (i == 0 || e->vals[j] != g_ring[i - 1].vals[j])
				seq_printf(m, " %04x=%08x", g_watch_offs[j], e->vals[j]);
		}
		seq_printf(m, " | 0808=%08x 1480=%08x c18=%08x c1c=%08x c34=%08x c3c=%08x q0=%08x q9=%08x q37=%08x q72=%08x q257=%08x\n",
			   e->afe_0808, e->br_1480, e->diag_c18, e->diag_c1c,
			   e->diag_c34, e->diag_c3c, e->tx_qam0, e->tx_qam9,
			   e->tx_qam37, e->tx_qam72, e->tx_qam257);
	}
	mutex_unlock(&g_ring_lock);
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(ro_trace);

static ssize_t ro_clear_write(struct file *f, const char __user *b,
			      size_t c, loff_t *p)
{
	mutex_lock(&g_ring_lock);
	g_count = 0;
	g_has_last = false;
	mutex_unlock(&g_ring_lock);
	capture_if_changed(true);
	return c;
}

static const struct file_operations ro_clear_fops = {
	.owner = THIS_MODULE,
	.write = ro_clear_write,
};

static int __init ro_snap_init(void)
{
	g_dmt = ioremap(0x1f900000UL, 0x20000UL);
	if (!g_dmt)
		return -ENOMEM;

	g_dir = debugfs_create_dir("econet_dmt_ro_snap", NULL);
	if (!IS_ERR_OR_NULL(g_dir)) {
		debugfs_create_file("trace", 0444, g_dir, NULL, &ro_trace_fops);
		debugfs_create_file("clear", 0200, g_dir, NULL, &ro_clear_fops);
	}

	g_task = kthread_run(ro_watch_fn, NULL, "ecnt-ro-watch");
	if (IS_ERR(g_task)) {
		long err = PTR_ERR(g_task);

		g_task = NULL;
		debugfs_remove_recursive(g_dir);
		iounmap(g_dmt);
		return (int)err;
	}
	pr_info("econet_dmt_ro_snap: v5 pasif G.994.1 izleyici hazir (regs=%zu, 5 ms)\n",
		RO_CAP_REGS);
	return 0;
}

static void __exit ro_snap_exit(void)
{
	if (g_task) {
		kthread_stop(g_task);
		g_task = NULL;
	}
	debugfs_remove_recursive(g_dir);
	if (g_dmt)
		iounmap(g_dmt);
	pr_info("econet_dmt_ro_snap: v5 kaldirildi\n");
}

module_init(ro_snap_init);
module_exit(ro_snap_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("EcoNet EN751221 salt okunur G.994.1 gecis izleyicisi v5");
