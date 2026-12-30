/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_vdsl_hw.h - TEQ, FEQ, TxTPSTC, RxTPSTC ve GDMA acik kaynak HAL
 */
#ifndef _ECONET_DMT_VDSL_HW_H_
#define _ECONET_DMT_VDSL_HW_H_

#include <linux/types.h>
#include "econet_dmt_hal.h"

struct ecnt_vdsl_blocks_snap {
	/* TxTPSTC */
	u32 txtpstc_ctrl;
	u32 txtpstc_ptm_norm;
	u32 txtpstc_ptm_err;
	u32 txtpstc_atm_cell;
	/* RxTPSTC */
	u32 rxtpstc_mode;
	u32 rxtpstc_state;
	/* FEQ */
	u32 feq_train_pat_w;
	u32 feq_op_modes_w;
	/* TEQ */
	u32 teq_ratio_chdly_w;
	u32 teq_peak_tap_w;
	u32 teq_real_chdly_idx;
	u32 teq_chdly_fsm_w;
	u32 teq_out_max_val;
	/* GDMA @ 0x1fb30000 */
	u32 gdma_done_int;
	u32 gdma_fin_sts;
	bool gdma_valid;
};

int ecnt_vdsl_hw_init_gdma(void);
void ecnt_vdsl_hw_exit_gdma(void);
void ecnt_vdsl_hw_read_blocks(const struct ecnt_dmt_hw *hw,
			      struct ecnt_vdsl_blocks_snap *out);
int ecnt_vdsl_hw_apply_17a_bandplan(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_apply_17a_timing(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_enable_feq_pilot_path(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_apply_rx_pipeline_17a(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_apply_rxfltr_ghs_19(struct ecnt_dmt_hw *hw, u16 gain);
int ecnt_vdsl_hw_apply_rxfltr_idx(struct ecnt_dmt_hw *hw, u8 idx, u16 gain);
int ecnt_vdsl_hw_apply_afe_mode_bits(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_set_rx_gain(struct ecnt_dmt_hw *hw, u16 gain);
int ecnt_vdsl_hw_clear_rx_sticky(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_apply_txfltr_ghs_1(struct ecnt_dmt_hw *hw, u32 gain, u32 pwr_gain);
int ecnt_vdsl_hw_apply_txfltr_ghs_11(struct ecnt_dmt_hw *hw, u32 gain, u32 pwr_gain);
int ecnt_vdsl_hw_set_txfltr_allpass(struct ecnt_dmt_hw *hw, bool allpass, bool upsample);
int ecnt_vdsl_hw_clear_tx_sticky(struct ecnt_dmt_hw *hw);
u32 ecnt_vdsl_hw_read_diag_ram(struct ecnt_dmt_hw *hw, u16 seq_idx);
int ecnt_vdsl_hw_apply_17a_rx_tx_bands(struct ecnt_dmt_hw *hw);
int ecnt_vdsl_hw_init_rx_feq_tbl_17a(struct ecnt_dmt_hw *hw);
void ecnt_vdsl_hw_read_soc_rx8(const struct ecnt_dmt_hw *hw, u8 out[8]);
int ecnt_vdsl_hw_run_teq_chdly(struct ecnt_dmt_hw *hw, u8 *out_fsm, u32 *out_chdly);
int ecnt_vdsl_hw_enable_cd1_feq_pll(struct ecnt_dmt_hw *hw, u16 pilot_tone);
int ecnt_vdsl_hw_train_cd1_feq_pat(struct ecnt_dmt_hw *hw, u16 pilot_tone, u8 trn_pat);
int ecnt_vdsl_hw_enter_17a_quiet1(struct ecnt_dmt_hw *hw,
				  u8 *p10_diff, u32 *p5d_ok, u32 *p5d_err);

/* M35: VDSL2 17a TX Discovery 1 donanim yardimcilari */
int ecnt_vdsl_hw_init_tx_cd1_17a(struct ecnt_dmt_hw *hw, u16 linear_gain, u8 gain_exp);
int ecnt_vdsl_hw_symgen_vdsl2_signal(struct ecnt_dmt_hw *hw, u8 state_type, u16 sym_len,
				     bool toggle_cp, bool toggle_ta,
				     u8 flags_29_30, bool toggle_pg);
int ecnt_vdsl_hw_symgen_vdsl2_synchro(struct ecnt_dmt_hw *hw, bool toggle_cp);
int ecnt_vdsl_hw_tx_soc_frame(struct ecnt_dmt_hw *hw, const u8 *hdlc_buf, u16 hdlc_len,
			      u16 data_syms, u16 idle_syms);

/* PBUS genislik-guvenli (sb/sh) QAM, PLL ve VDSL2 IRQ maske yardimcilari */
void ecnt_vdsl_hw_write_qam_cfg(struct ecnt_dmt_hw *hw, u16 hi, u16 lo);
void ecnt_vdsl_hw_write_qam_gain_ctrl(struct ecnt_dmt_hw *hw, u8 gain_exp,
				      u8 pl_first, u8 gain0_prbs);
void ecnt_vdsl_hw_write_qam_tcm(struct ecnt_dmt_hw *hw, u8 tcm_en, u16 tcm_param);
void ecnt_vdsl_hw_write_pll_cfg(struct ecnt_dmt_hw *hw, u8 bit_mode,
				u8 fmt, u8 holdover, u8 en);
void ecnt_vdsl_hw_write_pll_loop(struct ecnt_dmt_hw *hw, u8 test_mode, u8 kp, u8 ki);
void ecnt_vdsl_hw_set_single_int_mask(struct ecnt_dmt_hw *hw);

#endif /* _ECONET_DMT_VDSL_HW_H_ */
