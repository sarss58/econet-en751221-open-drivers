/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_compat.h - econet_ptm ve /proc/ecnt_dsl acik kaynak kopru arayuzu
 */
#ifndef _ECONET_DMT_COMPAT_H_
#define _ECONET_DMT_COMPAT_H_

#include <linux/types.h>

typedef void (*ecnt_dsl_event_cb_t)(int event, int arg);

/* econet_ptm.ko tarafindan beklenen drop-in sembol sozlesmesi */
extern int (*ptm_L2encap_gen_hook_func)(void *data, size_t len);
int ecnt_dmt_set_no_dummy_rw(int enable);
int ecnt_dmt_register_event_cb(ecnt_dsl_event_cb_t cb);
void ecnt_dmt_unregister_event_cb(void);
int ecnt_dmt_get_last_event(void);

/* Ic olay yayini ve /proc/ecnt_dsl yasam dongusu */
void ecnt_compat_notify_event(int event, int arg);
int ecnt_compat_proc_init(void);
void ecnt_compat_proc_exit(void);

#endif /* _ECONET_DMT_COMPAT_H_ */
