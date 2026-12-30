// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_compat.c - econet_ptm.ko ve /proc/ecnt_dsl acik kaynak kopru katmani
 *
 * Kapali ecnt_dmt_612.ko yerine dogrudan econet_ptm.ko ile calisabilecek
 * 5 standart kanca sembolunu ve /proc/ecnt_dsl/{status,metrics} arayuzunu saglar.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/spinlock.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "econet_dmt_compat.h"

int (*ptm_L2encap_gen_hook_func)(void *data, size_t len) = NULL;
EXPORT_SYMBOL(ptm_L2encap_gen_hook_func);

static DEFINE_SPINLOCK(g_cb_lock);
static ecnt_dsl_event_cb_t g_event_cb;
static int g_last_event;
static int g_last_arg;
static int g_no_dummy_rw;
static struct proc_dir_entry *g_proc_dir;

int ecnt_dmt_set_no_dummy_rw(int enable)
{
	WRITE_ONCE(g_no_dummy_rw, enable ? 1 : 0);
	pr_info("econet_dmt_open: no_dummy_rw=%d (open-compat)\n",
		READ_ONCE(g_no_dummy_rw));
	return 0;
}
EXPORT_SYMBOL(ecnt_dmt_set_no_dummy_rw);

int ecnt_dmt_register_event_cb(ecnt_dsl_event_cb_t cb)
{
	unsigned long flags;

	spin_lock_irqsave(&g_cb_lock, flags);
	g_event_cb = cb;
	spin_unlock_irqrestore(&g_cb_lock, flags);
	pr_info("econet_dmt_open: event callback kaydedildi (%px)\n", cb);
	return 0;
}
EXPORT_SYMBOL(ecnt_dmt_register_event_cb);

void ecnt_dmt_unregister_event_cb(void)
{
	unsigned long flags;

	spin_lock_irqsave(&g_cb_lock, flags);
	g_event_cb = NULL;
	spin_unlock_irqrestore(&g_cb_lock, flags);
	pr_info("econet_dmt_open: event callback kaldirildi\n");
}
EXPORT_SYMBOL(ecnt_dmt_unregister_event_cb);

int ecnt_dmt_get_last_event(void)
{
	return READ_ONCE(g_last_event);
}
EXPORT_SYMBOL(ecnt_dmt_get_last_event);

void ecnt_compat_notify_event(int event, int arg)
{
	unsigned long flags;
	ecnt_dsl_event_cb_t cb;

	WRITE_ONCE(g_last_event, event);
	WRITE_ONCE(g_last_arg, arg);
	pr_info("econet_dmt_open: compat event=%d arg=%d\n", event, arg);

	spin_lock_irqsave(&g_cb_lock, flags);
	cb = g_event_cb;
	if (cb)
		cb(event, arg);
	spin_unlock_irqrestore(&g_cb_lock, flags);
}

static int ecnt_proc_status_show(struct seq_file *m, void *v)
{
	seq_puts(m, "driver: econet_dmt_open (GPL-2.0, zero-blob)\n");
	seq_printf(m, "last_event: %d (arg=%d)\n",
		   READ_ONCE(g_last_event), READ_ONCE(g_last_arg));
	seq_printf(m, "ptm_hook: %s\n",
		   READ_ONCE(ptm_L2encap_gen_hook_func) ? "attached" : "detached");
	seq_printf(m, "no_dummy_rw: %d\n", READ_ONCE(g_no_dummy_rw));
	return 0;
}

static int ecnt_proc_status_open(struct inode *inode, struct file *file)
{
	return single_open(file, ecnt_proc_status_show, NULL);
}

static const struct proc_ops ecnt_proc_status_fops = {
	.proc_open    = ecnt_proc_status_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int ecnt_proc_metrics_show(struct seq_file *m, void *v)
{
	int ev = READ_ONCE(g_last_event);

	seq_printf(m, "link_state: %s\n",
		   ev == 1 ? "showtime" : (ev == 2 || ev == 3 ? "training" : "down"));
	seq_puts(m, "mode: vdsl2_open_lab\n");
	seq_printf(m, "profile: 17a\n");
	return 0;
}

static int ecnt_proc_metrics_open(struct inode *inode, struct file *file)
{
	return single_open(file, ecnt_proc_metrics_show, NULL);
}

static const struct proc_ops ecnt_proc_metrics_fops = {
	.proc_open    = ecnt_proc_metrics_open,
	.proc_read    = seq_read,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

int ecnt_compat_proc_init(void)
{
	g_proc_dir = proc_mkdir("ecnt_dsl", NULL);
	if (!g_proc_dir)
		return -ENOMEM;
	proc_create("status", 0444, g_proc_dir, &ecnt_proc_status_fops);
	proc_create("metrics", 0444, g_proc_dir, &ecnt_proc_metrics_fops);
	return 0;
}

void ecnt_compat_proc_exit(void)
{
	if (g_proc_dir) {
		remove_proc_subtree("ecnt_dsl", NULL);
		g_proc_dir = NULL;
	}
}
