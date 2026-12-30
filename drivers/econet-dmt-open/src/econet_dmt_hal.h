/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_hal.h - EcoNet EN751221 DMT/AFE donanim soyutlama katmani (HAL)
 */
#ifndef _ECONET_DMT_HAL_H_
#define _ECONET_DMT_HAL_H_

#include <linux/types.h>

struct ecnt_dmt_hw {
	void __iomem *dmt_base;
	void __iomem *scu_base;
	void __iomem *pll_base;
	void __iomem *chip_base;
	bool allow_hw_write;
};

struct ecnt_dmt_snapshot {
	u32 scu_rst_ctrl1;
	u32 scu_dmt_bank;
	u32 scu_strap_xtl;
	u32 scu_afe_ctrl;
	u32 pll_ulj_ctrl;
	u32 pll_fnpll_sts;
	u32 chip_214;
	u32 chip_218;
	u32 afe_cmd_sts;
	u32 afe_cmd_rdata;
	u32 afe_cmd_dir_page;
	u32 sys_version;
	u32 sys_int_sts;
	u32 sys_mode;
	u32 sys_fft;
	u32 sys_abist;
	u32 diag_rx_sym;
	u32 rxtpstc_mode;
	u32 rxtpstc_state;
	u32 atm_all;
	u32 atm_usr;
	u32 atm_hec;
};

/* Tamamen pasif (salt okunur) HAL fonksiyonlari */
int ecnt_hal_map(struct ecnt_dmt_hw *hw, bool allow_hw_write);
void ecnt_hal_unmap(struct ecnt_dmt_hw *hw);
void ecnt_hal_read_snapshot(const struct ecnt_dmt_hw *hw,
			    struct ecnt_dmt_snapshot *s);
u32 ecnt_hal_read_afe_bridge(const struct ecnt_dmt_hw *hw, u8 idx);
u16 ecnt_hal_symgen_free_size(const struct ecnt_dmt_hw *hw);
u8 ecnt_hal_symgen_free_state_size(const struct ecnt_dmt_hw *hw);

struct ecnt_abist_report {
	u8 status;
	u32 rpt0;
	u32 rpt1;
	u32 rpt2;
};

/* Yazma korumali M2/M3/M4 hazirlik fonksiyonlari (allow_hw_write == false ise -EPERM) */
int ecnt_hal_dmt_soft_reset(struct ecnt_dmt_hw *hw);
int ecnt_hal_afe_ext_trigger_read(struct ecnt_dmt_hw *hw, u32 afe_addr);
int ecnt_hal_afe_ext_read(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 *out_val);
int ecnt_hal_symgen_clr_fifo(struct ecnt_dmt_hw *hw);
int ecnt_hal_symgen_flush_data_fifo(struct ecnt_dmt_hw *hw);
int ecnt_hal_symgen_write_fifo(struct ecnt_dmt_hw *hw, const u8 *buf, u16 len);
int ecnt_hal_diag_set_b43_tones(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2);
int ecnt_hal_diag_read_ram(struct ecnt_dmt_hw *hw, u16 idx, u32 *out_val);
int ecnt_hal_set_int_mask_all(struct ecnt_dmt_hw *hw, bool enable);
int ecnt_hal_clear_isr(struct ecnt_dmt_hw *hw, u8 mask);
int ecnt_hal_set_loopback(struct ecnt_dmt_hw *hw, bool enable);
int ecnt_hal_set_digital_loopback(struct ecnt_dmt_hw *hw, u8 sys_lpbk, bool afe_dig_lpbk);
int ecnt_hal_abist_enable(struct ecnt_dmt_hw *hw, bool enable);
void ecnt_hal_abist_read_report(const struct ecnt_dmt_hw *hw,
				struct ecnt_abist_report *out);

#endif /* _ECONET_DMT_HAL_H_ */
