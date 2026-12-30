/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_afe.h - EcoNet EN751221 AFE (A60928 / EN7556) katmani
 */
#ifndef _ECONET_DMT_AFE_H_
#define _ECONET_DMT_AFE_H_

#include <linux/types.h>
#include "econet_dmt_hal.h"

struct ecnt_afe_info {
	u32 reg_2e;
	u32 reg_00;
	u32 reg_02;
	u32 reg_04;
	u32 chip_214;
	u32 chip_218;
	bool en7556_hint;
};

struct ecnt_afe_en7556_report {
	u32 reg_2e;
	u32 applied;
	u32 errors;
	u32 readback_00;
	u32 readback_02;
	u32 readback_04;
	u32 readback_06;
	u32 readback_09;
	u32 readback_11;
	u32 readback_16;
	u32 readback_1f;
};

int ecnt_afe_detect(struct ecnt_dmt_hw *hw, struct ecnt_afe_info *info);
int ecnt_afe_ext_write(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 val);
int ecnt_afe_ext_rmw(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 mask, u32 val);
int ecnt_afe_init_en7556_vdsl(struct ecnt_dmt_hw *hw,
			      struct ecnt_afe_en7556_report *rpt);
int ecnt_afe_init_en7556_full_showtime(struct ecnt_dmt_hw *hw, u32 *ok_cnt, u32 *err_cnt);
int ecnt_afe_write_bridge_slot(struct ecnt_dmt_hw *hw, u8 idx, u32 val);
int ecnt_afe_apply_vdsl_bridge_defaults(struct ecnt_dmt_hw *hw, u8 *mismatches);
int ecnt_afe_apply_full_vdsl_bridge(struct ecnt_dmt_hw *hw, u8 *mismatches);
struct ecnt_afe_ghs_report {
	u32 reg_2e;
	u32 p10_00;
	u32 p10_05;
	u32 p10_0a;
	u32 p5d_ok;
	u32 p5d_err;
	u32 rb_01;
	u32 rb_04;
	u32 rb_06;
	u32 rb_09;
	u32 rb_0a;
	u32 rb_12;
	u32 rb_13;
	u32 rb_19;
	u32 rb_1a;
	u8 p10_diff;
};

int ecnt_afe_init_en751221_vdsl_ghs(struct ecnt_dmt_hw *hw,
				    struct ecnt_afe_ghs_report *rpt);
int ecnt_afe_reduce_rx_gain_step(struct ecnt_dmt_hw *hw, u8 step);
int ecnt_afe_enable_datapath(struct ecnt_dmt_hw *hw);

#endif /* _ECONET_DMT_AFE_H_ */
