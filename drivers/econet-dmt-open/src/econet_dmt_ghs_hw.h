/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_ghs_hw.h - G.994.1 (G.hs) EN751221 donanim koprusu (M3.0)
 *
 * Saf protokol katmanini (econet_dmt_ghs.c) gercek SymGen / Diag / Feq
 * register'larina baglar.
 */
#ifndef _ECONET_DMT_GHS_HW_H_
#define _ECONET_DMT_GHS_HW_H_

#include <linux/types.h>
#include "econet_dmt_hal.h"
#include "econet_dmt_ghs.h"

/*
 * M23 tc3162_dmt.ko kesin ton sabitleri:
 * - GhsRTonesReq: HwDiagB43ToneIndexCfg(257, 383, 511) YALNIZCA s1[21284]==2 ise cagrilir.
 * - Silikon varsayilani: B43 (0x0c48=88, 0x0c4a=72, 0x0c4e=96), A43 (0x0c50=56, 0x0c52=40, 0x0c56=64).
 */
#define ECNT_GHS_B43_TONE0		257U
#define ECNT_GHS_B43_TONE1		383U
#define ECNT_GHS_B43_TONE2		511U
#define ECNT_GHS_V43_TONE0		257U
#define ECNT_GHS_V43_TONE1		383U
#define ECNT_GHS_V43_TONE2		511U

#define ECNT_GHS_A43_TONE0		72U
#define ECNT_GHS_A43_TONE1		88U
#define ECNT_GHS_A43_TONE2		96U
#define ECNT_GHS_B43C_TONE0		72U
#define ECNT_GHS_B43C_TONE1		88U
#define ECNT_GHS_B43C_TONE2		96U
#define ECNT_GHS_A43C_TONE0		40U
#define ECNT_GHS_A43C_TONE1		56U
#define ECNT_GHS_A43C_TONE2		64U

/* HwAfeEntry+0x364 -> s1[21320]=128 -> GhsRTonesReq/GhsRSilent1 HwPllFORMAT(3) */
#define ECNT_GHS_PLL_FMT_ADSL		1U
#define ECNT_GHS_PLL_FMT_VDSL		3U

#define ECNT_GHS_DIAG_MODE_IDLE		0U
#define ECNT_GHS_DIAG_MODE_DPSK		0U
#define ECNT_GHS_DIAG_MODE_RTONES	3U
#define ECNT_GHS_DIAG_MODE_TONE1_WAIT	4U
#define ECNT_GHS_INT_PERIOD_RTONES	3U
#define ECNT_GHS_CAPTURE_SAMPLES	64U
#define ECNT_GHS_DPSK_SAMPLES		64U

/* M6.1: Zaman serisi G.994.1 RX ornegi (pasif okuma) */
struct ecnt_ghs_rx_sample {
	u32 sym;
	u32 sig_detect;
	u32 rvb_sync32;
	u8 dpsk_raw;
	u8 st_ind;
	u8 seg_sync;
	u8 reserved;
};

/* Disassembly GhsDpskRx: 8 ornekte cogunluk oylamali bit cozucu */
struct ecnt_ghs_dpsk_dec {
	u8 win;
	u8 count;
	u8 last_bit;
};

static inline u8 ecnt_ghs_dpsk_sym_to_bit(u8 sym3)
{
	return (sym3 == 3U || sym3 >= 5U) ? 1U : 0U;
}

struct ecnt_ghs_tone_peak {
	u16 idx;
	u32 energy;
};

void ecnt_diag_find_top_tones(const u32 *ram, size_t count,
			      struct ecnt_ghs_tone_peak *top3);
void ecnt_ghs_dpsk_dec_init(struct ecnt_ghs_dpsk_dec *dec);
bool ecnt_ghs_dpsk_dec_push(struct ecnt_ghs_dpsk_dec *dec, u8 dpsk_raw,
			    u8 mode, u8 *out_bit);

int ecnt_ghs_hw_start_dmt_clock(struct ecnt_dmt_hw *hw);
int ecnt_ghs_hw_sys_reset_stock(struct ecnt_dmt_hw *hw, bool cold_bank);
int ecnt_ghs_hw_init_tones(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2);
int ecnt_ghs_hw_init_rtones(struct ecnt_dmt_hw *hw);
int ecnt_ghs_hw_set_tx_gain(struct ecnt_dmt_hw *hw, u32 gain);
int ecnt_ghs_hw_set_qam_pwr(struct ecnt_dmt_hw *hw, u32 pwr);
int ecnt_ghs_hw_tx_rtones_req(struct ecnt_dmt_hw *hw, bool mode1);
int ecnt_ghs_hw_tx_quiet(struct ecnt_dmt_hw *hw, u16 syms);
int ecnt_ghs_hw_tx_quiet_pg(struct ecnt_dmt_hw *hw, u16 syms, bool tx_pg, bool sym_pg);
int ecnt_ghs_hw_tx_rtone1(struct ecnt_dmt_hw *hw, bool tx_pg, bool sym_pg);
int ecnt_ghs_hw_tx_dpsk_byte(struct ecnt_dmt_hw *hw, u8 octet, bool tx_pg, bool sym_pg);
int ecnt_ghs_hw_set_single_int_mask(struct ecnt_dmt_hw *hw);
int ecnt_ghs_hw_set_diag_mode(struct ecnt_dmt_hw *hw, u8 mode);
int ecnt_ghs_hw_init_tx_qam_and_band(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2, u16 pwr);
int ecnt_ghs_hw_init_rx_feq_tbl(struct ecnt_dmt_hw *hw);
int ecnt_ghs_hw_reset_dmt_stock(struct ecnt_dmt_hw *hw, bool is_vdsl2);
int ecnt_ghs_hw_lock_carrier_pll(struct ecnt_dmt_hw *hw, u16 pilot_tone, u8 pll_fmt);
int ecnt_ghs_hw_enable_dpsk_rx(struct ecnt_dmt_hw *hw, bool enable);
u8 ecnt_ghs_hw_read_dpsk(const struct ecnt_dmt_hw *hw);
u8 ecnt_ghs_hw_read_dpsk_sym(const struct ecnt_dmt_hw *hw, u8 mode);
void ecnt_ghs_hw_sample_rx(const struct ecnt_dmt_hw *hw,
			   struct ecnt_ghs_rx_sample *out);
int ecnt_ghs_hw_tx_frame(struct ecnt_dmt_hw *hw, const struct ecnt_ghs_frame *f,
			 size_t *out_len, u16 *free_before, u16 *free_after,
			 u8 *state_free_after);
int ecnt_ghs_hw_capture_diag(struct ecnt_dmt_hw *hw, u32 *out, size_t count);

#endif /* _ECONET_DMT_GHS_HW_H_ */
