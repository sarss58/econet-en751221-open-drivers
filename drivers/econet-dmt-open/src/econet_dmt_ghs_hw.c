// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_ghs_hw.c - G.994.1 (G.hs) EN751221 donanim koprusu (M3.0)
 *
 * Tum yazma islemleri allow_hw_write=1 kilidine baglidir.
 */

#include <linux/kernel.h>
#include <linux/io.h>
#include <linux/errno.h>
#include <linux/delay.h>

#include "dmt_regs.h"
#include "econet_dmt_ghs_hw.h"
#include "econet_dmt_vdsl_hw.h"

/* HwSymGenDpskSym(sym_sel) karsiligi: 1 -> 0x00800049, 0 -> 0x0080004a */
static void ecnt_symgen_dpsk_sym(struct ecnt_dmt_hw *hw, bool active)
{
	u32 cmd = active ? 0x00800049U : 0x0080004aU;

	iowrite32(cmd, hw->dmt_base + ECNT_DMT_SYMGEN_DPSK_CTRL);
}

/* M8.0: DIAG_RAM icinden en guclu 3 C-TONES aday tonunu bul */
void ecnt_diag_find_top_tones(const u32 *ram, size_t count,
			      struct ecnt_ghs_tone_peak *top3)
{
	size_t i, j, k;

	if (!ram || !top3)
		return;
	for (j = 0; j < 3; j++) {
		top3[j].idx = 0;
		top3[j].energy = 0;
	}
	for (i = 0; i < count; i++) {
		u32 e = ram[i];

		for (j = 0; j < 3; j++) {
			if (e > top3[j].energy) {
				for (k = 2; k > j; k--)
					top3[k] = top3[k - 1];
				top3[j].idx = (u16)i;
				top3[j].energy = e;
				break;
			}
		}
	}
}

/* Disassembly GhsDpskRx: 8 ornek pencerede ones >= 6 -> 1 */
void ecnt_ghs_dpsk_dec_init(struct ecnt_ghs_dpsk_dec *dec)
{
	if (!dec)
		return;
	dec->win = 0;
	dec->count = 0;
	dec->last_bit = 0;
}

bool ecnt_ghs_dpsk_dec_push(struct ecnt_ghs_dpsk_dec *dec, u8 dpsk_raw,
			    u8 mode, u8 *out_bit)
{
	u8 sym3, bit, i, ones = 0;

	if (!dec)
		return false;

	sym3 = (mode == 1U) ? (dpsk_raw & 0x07U) : ((dpsk_raw >> 3) & 0x07U);
	bit = ecnt_ghs_dpsk_sym_to_bit(sym3);
	dec->win = (u8)((dec->win >> 1) | (bit << 7));
	dec->count++;
	if (dec->count < 8U)
		return false;

	dec->count = 0;
	for (i = 0; i < 8U; i++)
		if (dec->win & (1U << i))
			ones++;
	dec->last_bit = (ones >= 6U) ? 1U : 0U;
	if (out_bit)
		*out_bit = dec->last_bit;
	return true;
}

/* M1 VDSL2 yakalamasi + HwSysReset'ten alinan DMT sembol saati baslatma */
int ecnt_ghs_hw_start_dmt_clock(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_A);
	iowrite8(3, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_B);
	iowrite8(3, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_C);
	iowrite8(0, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_D);

	/* M1'de dogrulanan VDSL2 FFT/mode konfigurasyonu */
	iowrite8(3, hw->dmt_base + ECNT_DMT_SYS_XDSL_MODE_B);
	iowrite8(2, hw->dmt_base + ECNT_DMT_SYS_RX_FFT_B);
	iowrite8(4, hw->dmt_base + ECNT_DMT_SYS_RX_IDFT_B);
	iowrite8(2, hw->dmt_base + ECNT_DMT_SYS_TX_IFFT_B);
	return 0;
}

/*
 * M24: Stok dmtBankSet() + HwSysReset() karsiligi.
 * cold_bank=true ise 0x1fb00034=0x80050000, 0x1fb00084: 1 -> 200ms -> 0 uygular.
 * Ardindan HwSysReset (0x0030=0, 0x0031=3, 0x0036=3, 0x0037=0) + 0x0806=0 yazar.
 */
int ecnt_ghs_hw_sys_reset_stock(struct ecnt_dmt_hw *hw, bool cold_bank)
{
	if (!hw || !hw->dmt_base || !hw->scu_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	if (cold_bank) {
		iowrite32(0x80050000U, hw->scu_base + ECNT_SCU_RST_CTRL1);
		iowrite32(1U, hw->scu_base + ECNT_SCU_DMT_BANK);
		msleep(200);
		iowrite32(0U, hw->scu_base + ECNT_SCU_DMT_BANK);
		msleep(20);
	}

	iowrite8(3U, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_B);
	iowrite8(0U, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_A);
	iowrite8(0U, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_D);
	iowrite8(3U, hw->dmt_base + ECNT_DMT_SYS_RST_TRIG_C);
	/* Stok HwSysReset+0x60 -> HwAfeSetEdgeReset -> HwAfeSetCtrlEdge(1, 0, 0) */
	iowrite8(1U, hw->dmt_base + 0x0803);
	iowrite8(0U, hw->dmt_base + 0x0802);
	iowrite8(0U, hw->dmt_base + 0x0806);
	return 0;
}

int ecnt_ghs_hw_init_tones(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2)
{
	int rc;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* Diag: R-TONES-REQ modu (3), DPSK RX kapali, kesme periyodu = 3 */
	iowrite8(ECNT_GHS_DIAG_MODE_RTONES, hw->dmt_base + ECNT_DMT_DIAG_MODE);
	iowrite8(0, hw->dmt_base + ECNT_DMT_DIAG_DPSK_CTRL);
	iowrite8(ECNT_GHS_INT_PERIOD_RTONES, hw->dmt_base + ECNT_DMT_DIAG_INT_PERIOD);

	rc = ecnt_hal_diag_set_b43_tones(hw, t0, t1, t2);
	if (rc)
		return rc;

	/* Feq watch-tone 1..3'u ayni tonlara kilitle */
	iowrite16(t0, hw->dmt_base + ECNT_DMT_FEQ_WT_TONE(0));
	iowrite8(1, hw->dmt_base + ECNT_DMT_FEQ_WT_EN(0));
	iowrite16(t1, hw->dmt_base + ECNT_DMT_FEQ_WT_TONE(1));
	iowrite8(1, hw->dmt_base + ECNT_DMT_FEQ_WT_EN(1));
	iowrite16(t2, hw->dmt_base + ECNT_DMT_FEQ_WT_TONE(2));
	iowrite8(1, hw->dmt_base + ECNT_DMT_FEQ_WT_EN(2));

	/* TX veri ve state FIFO'larini sifirdan hazirla */
	ecnt_hal_symgen_flush_data_fifo(hw);
	ecnt_hal_symgen_clr_fifo(hw);
	return 0;
}

int ecnt_ghs_hw_init_rtones(struct ecnt_dmt_hw *hw)
{
	return ecnt_ghs_hw_init_tones(hw, ECNT_GHS_B43_TONE0,
				      ECNT_GHS_B43_TONE1, ECNT_GHS_B43_TONE2);
}

/* M10.0: HwTxFltrSetGain() karsiligi (GhsRTonesReq: 0x000f11b2) */
int ecnt_ghs_hw_set_tx_gain(struct ecnt_dmt_hw *hw, u32 gain)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(gain, hw->dmt_base + ECNT_DMT_TXFLTR_GAIN_W);
	return 0;
}

/* M11.0: HwQamSetRms4QamPwr() karsiligi (GhsDmtReset: 0x0016a09e) */
int ecnt_ghs_hw_set_qam_pwr(struct ecnt_dmt_hw *hw, u32 pwr)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(pwr & 0x001fffffU, hw->dmt_base + ECNT_DMT_QAM_RMS_4QAM_PWR);
	return 0;
}

/* M10.0: HwSymGenToneReq() karsiligi (gercek R-TONES-REQ carrier sinyali) */
int ecnt_ghs_hw_tx_rtones_req(struct ecnt_dmt_hw *hw, bool mode1)
{
	u32 cmd = mode1 ? ECNT_DMT_SYMGEN_CMD_TONE_REQ_M1 :
			  ECNT_DMT_SYMGEN_CMD_TONE_REQ;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(cmd, hw->dmt_base + ECNT_DMT_SYMGEN_DPSK_CTRL);
	return 0;
}

/* M12.0: HwSymGenQuiet(syms) -> HwSymGenSignal(0, syms, ...) (+0x0500) */
int ecnt_ghs_hw_tx_quiet_pg(struct ecnt_dmt_hw *hw, u16 syms, bool tx_pg, bool sym_pg)
{
	u32 cmd = 0x00800000U | (((u32)syms & 0xffffU) << 6);

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	if (tx_pg)
		cmd |= BIT(24);
	if (sym_pg)
		cmd |= BIT(22);
	iowrite32(cmd, hw->dmt_base + ECNT_DMT_SYMGEN_DPSK_CTRL);
	return 0;
}

int ecnt_ghs_hw_tx_quiet(struct ecnt_dmt_hw *hw, u16 syms)
{
	return ecnt_ghs_hw_tx_quiet_pg(hw, syms, false, false);
}

/*
 * M24: Stok GhsRTone1+0x130 -> HwSymGenDpskSym(0) karsiligi (R-TONE1).
 * 0x0080004a (+ bit24=tx_pg, bit22=sym_pg): faz-sabit tasiyici yayini.
 */
int ecnt_ghs_hw_tx_rtone1(struct ecnt_dmt_hw *hw, bool tx_pg, bool sym_pg)
{
	u32 cmd = 0x0080004aU;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	if (tx_pg)
		cmd |= BIT(24);
	if (sym_pg)
		cmd |= BIT(22);
	iowrite32(cmd, hw->dmt_base + ECNT_DMT_SYMGEN_DPSK_CTRL);
	return 0;
}

/*
 * M24: Stok GhsDpskMsgTx(octet) karsiligi (R-FLAG1=0x7e ve G.994.1 mesaj TX).
 * Veri FIFO >= 1024 B bossa 1 bayt yazar ve HwSymGenSignal(2, 64) (64 sembol = 8 bit)
 * gonderir; FIFO doluysa -EAGAIN doner.
 */
int ecnt_ghs_hw_tx_dpsk_byte(struct ecnt_dmt_hw *hw, u8 octet, bool tx_pg, bool sym_pg)
{
	u32 cmd = 0x00801002U; /* type=2, syms=64 (64<<6=0x1000), bit23=1 */

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	if (ecnt_hal_symgen_free_size(hw) < 1024U)
		return -EAGAIN;
	if (ecnt_hal_symgen_free_state_size(hw) == 0U)
		return -EAGAIN;

	iowrite8(octet, hw->dmt_base + ECNT_DMT_SYMGEN_FIFO_DATA);
	if (tx_pg)
		cmd |= BIT(24);
	if (sym_pg)
		cmd |= BIT(22);
	iowrite32(cmd, hw->dmt_base + ECNT_DMT_SYMGEN_DPSK_CTRL);
	return 0;
}

/* G.994.1 tekil sembol kesme maskesi (5x sb: +0x000c..0x000f=0,1,1,0 ve +0x0013=1) */
int ecnt_ghs_hw_set_single_int_mask(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0U, hw->dmt_base + 0x000cU);
	iowrite8(1U, hw->dmt_base + 0x000dU);
	iowrite8(1U, hw->dmt_base + 0x000eU);
	iowrite8(0U, hw->dmt_base + 0x000fU);
	iowrite8(1U, hw->dmt_base + 0x0013U);
	return 0;
}

int ecnt_ghs_hw_set_diag_mode(struct ecnt_dmt_hw *hw, u8 mode)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(mode & 0x0fU, hw->dmt_base + ECNT_DMT_DIAG_MODE);
	return 0;
}

/*
 * M16.5: GhsHwBandReset + GhsTxTabSetInit / HwQamTxTblWrite (@ DMT_BASE + 0xc000)
 * Onceden vdsl_17a_apply TX bandini 871..1205'e aliyordu ve 0xc000 tablosu hic yazilmiyordu!
 */
int ecnt_ghs_hw_init_tx_qam_and_band(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2, u16 pwr)
{
	u16 i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/*
	 * M18.3 DUZELTME: HwTxBandSetTxBand / HwRxBandSetRxBand jump table kanitina gore
	 * gercek BAND[0] ofsetleri:
	 *   TX_BAND[0]: start=0x0e02, end=0x0e00, TX_BAND_TOT[0]=0x0e46
	 *   RX_BAND[0]: start=0x0e82, end=0x0e80, RX_BAND_TOT[0]=0x0ec6
	 * (0x0e3e/0x0e3c BAND[15], 0x0e7e TOT[14] idi!)
	 */
	iowrite16(0U, hw->dmt_base + 0x0e02);
	iowrite16(1023U, hw->dmt_base + 0x0e00);
	iowrite16(1024U, hw->dmt_base + 0x0e46);
	iowrite16(1024U, hw->dmt_base + 0x001e);

	iowrite16(0U, hw->dmt_base + 0x0e82);
	iowrite16(511U, hw->dmt_base + 0x0e80);
	iowrite16(512U, hw->dmt_base + 0x0ec6);
	iowrite16(512U, hw->dmt_base + 0x001c);
	iowrite8(1U, hw->dmt_base + 0x0023);

	/* HwQamTxTblWrite(0, idx[0..1023], pwr, 1024) @ DMT_BASE + 0xc000 */
	for (i = 0; i < 1024U; i++) {
		u32 gain = (i == t0 || i == t1 || i == t2) ?
			   ((u32)(pwr & 0x0fffU) << 16) : 0U;

		iowrite32(gain | (i & 0x0fffU), hw->dmt_base + 0xc000U + ((u32)i * 4U));
	}
	return 0;
}

/*
 * M16.3: GhsRSilent1 disassembly ile birebir dogrulanan FEQ pilot + DMT PLL kilidi
 *   HwFeqSetPilotNum(0)          @ +0x0a29
 *   HwFeqSetPilot1Index(pilot)   @ +0x0a2e (A43-Lo:64, A43-Hi:96, B43:257)
 *   HwFeqSetOpMode(0x0700, 4)    @ +0x0a0f
 *   HwFeqSetOpMode(0x3000, 0)    @ +0x0a0e
 *   HwPll(1)                     @ +0x0ac3
 *   HwPllHoldOver(0)             @ +0x0ac2
 *   HwPllSetKiKp(2, 2)           @ +0x0acb=2, +0x0aca=2
 *   HwPllSetBitMode(0)           @ +0x0ac0
 *   HwPllFORMAT(pll_fmt)         @ +0x0ac1 (3=VDSL, 1=ADSL)
 */

/*
 * M22: GhsRxTabSetInit + HwFeqRxTblWrite (tc3162_dmt.asm)
 *   0x0a7b = 0 (table page 0)
 *   2912 girdi @ DMT_BASE + 0x8000 (stride=4):
 *     i < 512  -> 0x10000000 | i  (gain=0x1000<<16, bits=0, idx=i, swap=0)
 *     i >= 512 -> 0x10000000
 */
int ecnt_ghs_hw_init_rx_feq_tbl(struct ecnt_dmt_hw *hw)
{
	u16 i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0U, hw->dmt_base + 0x0a7b);
	for (i = 0; i < 2912U; i++) {
		u32 entry = 0x10000000U | ((i < 512U) ? (u32)i : 0U);

		iowrite8(0U, hw->dmt_base + 0x0a7a);
		iowrite32(entry, hw->dmt_base + 0x8000U + ((u32)i * 4U));
	}
	return 0;
}

int ecnt_ghs_hw_lock_carrier_pll(struct ecnt_dmt_hw *hw, u16 pilot_tone, u8 pll_fmt)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0U, hw->dmt_base + 0x0a29);
	iowrite16(pilot_tone, hw->dmt_base + 0x0a2e);
	iowrite8(4U, hw->dmt_base + 0x0a0f);
	iowrite8(0U, hw->dmt_base + 0x0a0e);

	iowrite8(1U, hw->dmt_base + 0x0ac3);
	iowrite8(0U, hw->dmt_base + 0x0ac2);
	iowrite8(2U, hw->dmt_base + 0x0acb);
	iowrite8(2U, hw->dmt_base + 0x0aca);
	iowrite8(0U, hw->dmt_base + 0x0ac0);
	iowrite8(pll_fmt, hw->dmt_base + 0x0ac1);
	return 0;
}

int ecnt_ghs_hw_enable_dpsk_rx(struct ecnt_dmt_hw *hw, bool enable)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* Stok GhsRSilent1/GhsRTone1 sirasi: acikken mode=0/dpsk=1, kapaliyken dpsk=0/mode=3 */
	if (enable) {
		iowrite8(ECNT_GHS_DIAG_MODE_DPSK, hw->dmt_base + ECNT_DMT_DIAG_MODE);
		iowrite8(1, hw->dmt_base + ECNT_DMT_DIAG_DPSK_CTRL);
	} else {
		iowrite8(0, hw->dmt_base + ECNT_DMT_DIAG_DPSK_CTRL);
		iowrite8(ECNT_GHS_DIAG_MODE_RTONES, hw->dmt_base + ECNT_DMT_DIAG_MODE);
	}
	return 0;
}

/* HwDiagReadDpsk() karsiligi: canli G.994.1 RX DPSK byte (pasif okuma) */
u8 ecnt_ghs_hw_read_dpsk(const struct ecnt_dmt_hw *hw)
{
	return ioread8(hw->dmt_base + ECNT_DMT_DIAG_DPSK_DATA);
}

/* Disassembly HwDiagReadDpsk(mode): mode==1 -> bit[2:0], diger -> bit[5:3] */
u8 ecnt_ghs_hw_read_dpsk_sym(const struct ecnt_dmt_hw *hw, u8 mode)
{
	u8 raw = ecnt_ghs_hw_read_dpsk(hw);

	return (mode == 1U) ? (raw & 0x07U) : ((raw >> 3) & 0x07U);
}

/* M6.1: Tek adimda DPSK ve sinyal algilama durumlarini ornekle */
void ecnt_ghs_hw_sample_rx(const struct ecnt_dmt_hw *hw,
			   struct ecnt_ghs_rx_sample *out)
{
	if (!hw || !hw->dmt_base || !out)
		return;

	out->sym = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT);
	out->sig_detect = ioread32(hw->dmt_base + ECNT_DMT_DIAG_SIG_DETECT);
	out->st_ind = ioread8(hw->dmt_base + ECNT_DMT_DIAG_ST_INDICATION) & 0x01U;
	out->seg_sync = ioread8(hw->dmt_base + ECNT_DMT_DIAG_SEG_SYNC_SYM);
	out->dpsk_raw = ioread8(hw->dmt_base + ECNT_DMT_DIAG_DPSK_DATA);
	out->rvb_sync32 = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RVB_SYNC32);
	out->reserved = 0;
}

int ecnt_ghs_hw_tx_frame(struct ecnt_dmt_hw *hw, const struct ecnt_ghs_frame *f,
			 size_t *out_len, u16 *free_before, u16 *free_after,
			 u8 *state_free_after)
{
	u8 wire[GHS_MAX_FRAME_LEN + 8];
	size_t wlen = 0;
	int rc;

	if (!hw || !f)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	rc = ecnt_ghs_encode_frame(f, wire, sizeof(wire), &wlen);
	if (rc)
		return rc;

	rc = ecnt_hal_symgen_flush_data_fifo(hw);
	if (rc)
		return rc;
	if (free_before)
		*free_before = ecnt_hal_symgen_free_size(hw);

	rc = ecnt_hal_symgen_write_fifo(hw, wire, (u16)wlen);
	if (rc)
		return rc;
	if (free_after)
		*free_after = ecnt_hal_symgen_free_size(hw);

	/* DPSK sembol ureticisine komut dusur */
	ecnt_symgen_dpsk_sym(hw, true);
	if (state_free_after)
		*state_free_after = ecnt_hal_symgen_free_state_size(hw);
	if (out_len)
		*out_len = wlen;
	return 0;
}

int ecnt_ghs_hw_capture_diag(struct ecnt_dmt_hw *hw, u32 *out, size_t count)
{
	size_t i;
	int rc;

	if (!hw || !out)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	for (i = 0; i < count; i++) {
		rc = ecnt_hal_diag_read_ram(hw, (u16)i, &out[i]);
		if (rc)
			return rc;
	}
	return 0;
}

/*
 * M23: tc3162_dmt.ko GhsDmtReset() birebir uygulamasi (s1[21322]==112, s1[21331]==0, s1[21859]==0).
 * Showtime kalintisi birakmaz:
 *   1. GhsHwDmtSysReset (is_vdsl2 -> s3[929]==1: TxIdft=7, TxIfft=0, xDSLMode=0; else 0, 2, 3)
 *   2. GhsHwBandReset (TxBand=0..1023/0..63, RxBand=0..511)
 *   3. HwSymGenSignal(QUIET, 1)
 *   4. GhsHwFFTIFFTReset (FFT=15024/0x3ab0, IFFT=10922/0x2aaa veya 3728/0x0e90)
 *   5. GhsRxTabSetInit (0x8000, 2912 girdi)
 *   6. HwQamSetRms4QamPwr(0x0016a09e)
 *   7. GhsHwFilterReset (TxFltr[11] len=85, 0x0888=0x000f11b2, PwrGain=0x01000000/0x00800000,
 *                        DoutScale=0, RxFltr[18] len=30 gain=0x1000)
 *   8. HwDiagSetDiagMode(3)
 *   9. GhsHwTeqReset (bypass + coeff=0)
 */
int ecnt_ghs_hw_reset_dmt_stock(struct ecnt_dmt_hw *hw, bool is_vdsl2)
{
	u16 fft_steal = 15024U; /* 0x3ab0 */
	u16 ifft_steal = is_vdsl2 ? 10922U : 3728U; /* 0x2aaa / 0x0e90 */
	u16 tx_end = is_vdsl2 ? 1023U : 63U;
	u16 tx_num = is_vdsl2 ? 1024U : 64U;
	u32 pwr_gain = is_vdsl2 ? 0x01000000U : 0x00800000U;
	int rc;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* 1. GhsHwDmtSysReset (+ Showtime Beta/Diag kalinti temizligi) */
	iowrite32(0x00000000U, hw->dmt_base + 0x0024); /* RxBeta/TxBeta = 0 */
	iowrite32(0x00000000U, hw->dmt_base + 0x0028); /* TxCpCs = 0 */
	iowrite32(0x00000000U, hw->dmt_base + 0x002c); /* RxCpCe = 0 */
	iowrite8(is_vdsl2 ? 7U : 0U, hw->dmt_base + 0x0015); /* TxIdft */
	iowrite8(is_vdsl2 ? 0U : 2U, hw->dmt_base + 0x001b); /* TxIfft */
	iowrite8(4U, hw->dmt_base + 0x001a);                 /* RxIdft */
	iowrite8(2U, hw->dmt_base + 0x0019);                 /* RxFft */
	iowrite8(is_vdsl2 ? 0U : 3U, hw->dmt_base + 0x0017); /* xDSLMode */
	iowrite32(48U, hw->dmt_base + 0x051c);               /* HwSymGenGenericPrbs(48, 6) */
	iowrite32(6U, hw->dmt_base + 0x0520);
	/* IFFT bit-steal (HwIfftBitStealing) */
	iowrite8(ifft_steal & 3U, hw->dmt_base + 0x05c3);
	iowrite8((ifft_steal >> 2) & 3U, hw->dmt_base + 0x05c2);
	iowrite8((ifft_steal >> 4) & 3U, hw->dmt_base + 0x05c1);
	iowrite8((ifft_steal >> 6) & 3U, hw->dmt_base + 0x05c0);
	iowrite8((ifft_steal >> 8) & 3U, hw->dmt_base + 0x05c7);
	iowrite8((ifft_steal >> 10) & 3U, hw->dmt_base + 0x05c6);
	iowrite8((ifft_steal >> 12) & 3U, hw->dmt_base + 0x05c5);
	/* HwTxWindowReset(0) / HwRxWindowReset(0) / HwRxWindowActive(0) */
	iowrite8(1U, hw->dmt_base + 0x0781);
	iowrite8(0U, hw->dmt_base + 0x0782);
	iowrite8(0U, hw->dmt_base + 0x0781);
	iowrite8(0U, hw->dmt_base + 0x07a0);
	iowrite8(0U, hw->dmt_base + 0x07a1);

	/* 2. GhsHwBandReset */
	iowrite16(0U, hw->dmt_base + 0x0e02);
	iowrite16(tx_end, hw->dmt_base + 0x0e00);
	iowrite16(tx_num, hw->dmt_base + 0x0e46);
	iowrite16(tx_num, hw->dmt_base + 0x001e);
	iowrite16(0U, hw->dmt_base + 0x0e82);
	iowrite16(511U, hw->dmt_base + 0x0e80);
	iowrite16(512U, hw->dmt_base + 0x0ec6);
	iowrite16(512U, hw->dmt_base + 0x001c);
	iowrite8(1U, hw->dmt_base + 0x0023);

	/* 3. HwSymGenSignal(QUIET, 1, a2=1, a3=0) -> bit22=1 */
	ecnt_ghs_hw_tx_quiet_pg(hw, 1U, false, true);

	/* 4. GhsHwFFTIFFTReset */
	iowrite8(fft_steal & 3U, hw->dmt_base + 0x0583);
	iowrite8((fft_steal >> 2) & 3U, hw->dmt_base + 0x0582);
	iowrite8((fft_steal >> 4) & 3U, hw->dmt_base + 0x0581);
	iowrite8((fft_steal >> 6) & 3U, hw->dmt_base + 0x0580);
	iowrite8((fft_steal >> 8) & 3U, hw->dmt_base + 0x0587);
	iowrite8((fft_steal >> 10) & 3U, hw->dmt_base + 0x0586);
	iowrite8((fft_steal >> 12) & 3U, hw->dmt_base + 0x0585);

	/* 5. GhsRxTabSetInit (0x8000, 2912 girdi) */
	rc = ecnt_ghs_hw_init_rx_feq_tbl(hw);
	if (rc)
		return rc;

	/* 6. HwQamSetRms4QamPwr(0x0016a09e) + Showtime QAM kalinti temizligi */
	ecnt_vdsl_hw_write_qam_cfg(hw, 0x0000U, 0x0000U);
	ecnt_vdsl_hw_write_qam_tcm(hw, 0U, 0x0000U);
	ecnt_ghs_hw_set_qam_pwr(hw, ECNT_DMT_QAM_RMS_4QAM_VAL);

	/* 7. GhsHwFilterReset: TxFltr[11] (len=85) + RxFltr[18] (len=30, gain=0x1000) */
	rc = ecnt_vdsl_hw_apply_txfltr_ghs_11(hw, 0x000f11b2U, pwr_gain);
	if (rc)
		return rc;
	rc = ecnt_vdsl_hw_apply_rxfltr_idx(hw, 18U, 0x1000U);
	if (rc)
		return rc;

	/* 8. HwDiagSetDiagMode(3) + Showtime Diag/Superframe IRQ kalinti temizligi */
	iowrite32(0x00000000U, hw->dmt_base + 0x0c00); /* 0x0c01=0 */
	iowrite32(0x00000000U, hw->dmt_base + 0x0c08); /* 0x0c0a=0 (superframe IRQ kapat) */
	iowrite32(0x00000000U, hw->dmt_base + 0x0c40); /* AvgWatchPwrEn = 0 */
	iowrite8(0U, hw->dmt_base + 0x0c38);
	iowrite8(ECNT_GHS_DIAG_MODE_RTONES, hw->dmt_base + ECNT_DMT_DIAG_MODE);

	/* 9. GhsHwTeqReset (HwTeqBypass + HwTeqWriteFltrCoeff(0,0,0)) */
	iowrite8(0U, hw->dmt_base + 0x0901);
	iowrite8(0U, hw->dmt_base + 0x0902);
	iowrite8(0U, hw->dmt_base + 0x0903);
	iowrite32(0x00000000U, hw->dmt_base + 0x0908); /* MIPS32 BE: 0x090b=1 kalintisini sil */
	iowrite16(0U, hw->dmt_base + 0x094c);
	iowrite16(0U, hw->dmt_base + 0x094e);
	iowrite16(0U, hw->dmt_base + 0x0952);
	return 0;
}
