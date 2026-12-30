// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_vdsl_hw.c - TEQ, FEQ, TxTPSTC, RxTPSTC ve GDMA HAL (M4.4..M7.2)
 */

#include <linux/kernel.h>
#include <linux/export.h>
#include <linux/io.h>
#include <linux/string.h>
#include <linux/errno.h>

#include <linux/delay.h>

#include "dmt_regs.h"
#include "econet_dmt_afe.h"
#include "econet_dmt_ghs_hw.h"
#include "econet_dmt_vdsl2.h"
#include "econet_dmt_vdsl_hw.h"

static void __iomem *g_gdma_base;

int ecnt_vdsl_hw_init_gdma(void)
{
	g_gdma_base = ioremap(ECNT_GDMA_PHYS_BASE, ECNT_GDMA_PHYS_SIZE);
	if (!g_gdma_base)
		return -ENOMEM;
	return 0;
}

void ecnt_vdsl_hw_exit_gdma(void)
{
	if (g_gdma_base) {
		iounmap(g_gdma_base);
		g_gdma_base = NULL;
	}
}

void ecnt_vdsl_hw_read_blocks(const struct ecnt_dmt_hw *hw,
			      struct ecnt_vdsl_blocks_snap *out)
{
	if (!hw || !hw->dmt_base || !out)
		return;

	memset(out, 0, sizeof(*out));

	out->txtpstc_ctrl     = ioread32(hw->dmt_base + ECNT_DMT_TXTPSTC_CTRL);
	out->txtpstc_ptm_norm = ioread32(hw->dmt_base + ECNT_DMT_TXTPSTC_PTM_NORM_CNT);
	out->txtpstc_ptm_err  = ioread32(hw->dmt_base + ECNT_DMT_TXTPSTC_PTM_ERR_CNT);
	out->txtpstc_atm_cell = ioread32(hw->dmt_base + ECNT_DMT_TXTPSTC_ATM_CELL);

	out->rxtpstc_mode     = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_MODE);
	out->rxtpstc_state    = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_STATE);

	out->feq_train_pat_w  = ioread32(hw->dmt_base + ECNT_DMT_FEQ_TRAIN_PAT);
	out->feq_op_modes_w   = ioread32(hw->dmt_base + ECNT_DMT_FEQ_OP_MODES);

	out->teq_ratio_chdly_w  = ioread32(hw->dmt_base + ECNT_DMT_TEQ_RATIO_CHDLY);
	out->teq_peak_tap_w     = ioread32(hw->dmt_base + ECNT_DMT_TEQ_PEAK_TAP_W);
	out->teq_real_chdly_idx = ioread32(hw->dmt_base + ECNT_DMT_TEQ_REAL_CHDLY_IDX);
	out->teq_chdly_fsm_w    = ioread32(hw->dmt_base + ECNT_DMT_TEQ_CHDLY_FSM_W);
	out->teq_out_max_val    = ioread32(hw->dmt_base + ECNT_DMT_TEQ_OUT_MAX_VAL);

	if (g_gdma_base) {
		out->gdma_valid    = true;
		out->gdma_done_int = ioread32(g_gdma_base + ECNT_GDMA_DONE_INT);
		out->gdma_fin_sts  = ioread32(g_gdma_base + ECNT_GDMA_FIN_STS);
	}
}

/* Canli Showtime olcumuyle dogrulanan VDSL2 17a US1/US2 bant ve pilot yazimi */
int ecnt_vdsl_hw_apply_17a_bandplan(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(ECNT_DMT_BAND_17A_US1_VAL, hw->dmt_base + ECNT_DMT_BAND_US1);
	iowrite32(ECNT_DMT_BAND_17A_US2_VAL, hw->dmt_base + ECNT_DMT_BAND_US2);
	iowrite32(ECNT_DMT_FEQ_17A_PILOT_VAL, hw->dmt_base + ECNT_DMT_FEQ_PILOT1_IDX);
	return 0;
}

/* Canli Showtime TxCpCs (0x0028) + RxCpCe (0x002c) + RxTPSTC ErrCnt (bit 25) */
int ecnt_vdsl_hw_apply_17a_timing(struct ecnt_dmt_hw *hw)
{
	u32 v;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* M35r stok rontgen: HwSysSetTxCpCs(320,320) & HwSysSetRxCpCe(0,640) - birebir 16-bit sh! */
	iowrite16(320U, hw->dmt_base + 0x002a);
	iowrite16(320U, hw->dmt_base + 0x0028);
	iowrite16(0U,   hw->dmt_base + 0x002e);
	iowrite16(640U, hw->dmt_base + 0x002c);
	iowrite8(1U,    hw->dmt_base + 0x07a7); /* HwRxWindowUpdateCeSw(1) - Vdsl2HwDmtSysReset */

	/* HwRxTPSTCDecoderErrorCounterEn(1) -> bit 25 (0x02000000) */
	v = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_MODE);
	iowrite32(v | BIT(25), hw->dmt_base + ECNT_DMT_RXTPSTC_MODE);
	return 0;
}

/* M7.2: showtime_live_snap.txt + HwFeq* disassembly ile dogrulanan pilot/FEQ yolu */
int ecnt_vdsl_hw_enable_feq_pilot_path(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1U, hw->dmt_base + ECNT_DMT_FEQ_CTRL_W + 1);      /* HwFeqAutoTrnPatGen(1) */
	iowrite8(1U, hw->dmt_base + ECNT_DMT_FEQ_PILOT_CFG_W + 3); /* HwFeqPllActFeqFilt(1) */
	iowrite8(4U, hw->dmt_base + ECNT_DMT_FEQ_STEP_UTHR_W + 3); /* HwFeqSetUThreshold(4) */
	return 0;
}

/*
 * M7.5: showtime_rx_pipeline_snap.txt (sifir kesintili canli stok Showtime)
 * olcumuyle dogrulanan RXFLTR / AGC / Window / IFFT-FFT / TEQ / PLL veri yolu.
 */
struct ecnt_reg_u32_init {
	u32 off;
	u32 val;
};

static const struct ecnt_reg_u32_init ecnt_rx_pipe_17a_tbl[] = {
	/* IFFT/FFT olcekleme & enable (0x0580..0x05d8) */
	{ 0x0580, 0x02020202U }, { 0x0584, 0x00010202U },
	{ 0x0588, 0x02020202U }, { 0x058c, 0x00010202U },
	{ 0x05a0, 0x02020202U }, { 0x05a4, 0x00010202U },
	{ 0x05a8, 0x02020202U }, { 0x05ac, 0x00010202U },
	{ 0x05c0, 0x02020202U }, { 0x05c4, 0x00010202U },
	{ 0x05c8, 0x02020202U }, { 0x05cc, 0x00010202U },
	{ 0x05d8, 0x00000101U },
	/* RFI varsayilan */
	{ 0x0604, 0x0000ffffU }, { 0x0628, 0x12121212U }, { 0x062c, 0x12121212U },
	/* Window */
	{ 0x0780, 0x000000e0U }, { 0x0794, 0x10000000U },
	{ 0x07a0, 0x01000100U }, { 0x07a4, 0x01000000U },
	/* AGC */
	{ 0x07c0, 0x00000100U },
	/* TXFLTR / RXFLTR (M35r stok CD1 rontgen: 0888=000caddc, 08c4=1000) */
	{ 0x0888, 0x000caddcU }, { 0x088c, 0x00000054U },
	{ 0x0894, 0x0000a296U }, { 0x0898, 0x00800000U },
	{ 0x08c0, 0x00000000U }, { 0x08c4, 0x00001000U },
	{ 0x08c8, 0x0000001dU }, { 0x08cc, 0x001e6666U },
	/* TEQ (M35r stok CD1 rontgen: yalnizca guvenli 32-bit TEQ kayitlari) */
	{ 0x0908, 0x00000001U }, { 0x0928, 0x00000100U },
	{ 0x092c, 0x10000001U }, { 0x0930, 0x0002001fU },
	{ 0x0938, 0x00002000U },
};

int ecnt_vdsl_hw_apply_rx_pipeline_17a(struct ecnt_dmt_hw *hw)
{
	size_t i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	for (i = 0; i < ARRAY_SIZE(ecnt_rx_pipe_17a_tbl); i++)
		iowrite32(ecnt_rx_pipe_17a_tbl[i].val,
			  hw->dmt_base + ecnt_rx_pipe_17a_tbl[i].off);
	/* PLL (calisan m35m degerleri; sb yazimlari, 0x0ac8 ve 0x0ad8 RO dokunulmaz) */
	ecnt_vdsl_hw_write_pll_cfg(hw, 0U, 3U, 1U, 1U);
	ecnt_vdsl_hw_write_pll_loop(hw, 0U, 0U, 7U);
	iowrite32(0x08000000U, hw->dmt_base + 0x0adcU);
	return 0;
}

/* HwRxFltrReset(idx=19, len=30) - VDSL2 G.994.1 Biquad IIR katsayilari (.data+0xb66c) */
static const u32 ecnt_rxfltr_ghs_19_coef[30] = {
	0x000fcd98U, 0xfff81e16U, 0x0000c49cU, 0xffff3f33U, 0x0000624eU, 0x000f9897U,
	0xfff85aaeU, 0x0000c49cU, 0xffff4203U, 0x0000624eU, 0x000f7251U, 0xfff88996U,
	0x0000c49cU, 0xffff656aU, 0x0000624eU, 0x003e04cfU, 0xffe0e9b8U, 0x0039999aU,
	0xffc6d395U, 0x001ccccdU, 0x003a7d57U, 0xffe41871U, 0x0039999aU, 0xffc6a7c6U,
	0x001ccccdU, 0x00302aa0U, 0xffed2fb2U, 0x0039999aU, 0xffc67042U, 0x001ccccdU,
};

int ecnt_vdsl_hw_apply_rxfltr_ghs_19(struct ecnt_dmt_hw *hw, u16 gain)
{
	size_t i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* HwRxFltrReset sirasi: 0x08c3=1 -> gain(0x08c6) -> coef[0..29](0x08cb/0x08cc) -> 0x08c3=0 */
	iowrite8(1U, hw->dmt_base + 0x08c3);
	iowrite16(gain, hw->dmt_base + 0x08c6);
	for (i = 0; i < ARRAY_SIZE(ecnt_rxfltr_ghs_19_coef); i++) {
		iowrite8((u8)i, hw->dmt_base + 0x08cb);
		iowrite32(ecnt_rxfltr_ghs_19_coef[i], hw->dmt_base + 0x08cc);
	}
	iowrite8(0U, hw->dmt_base + 0x08c3);
	return 0;
}

/* HwRxFltrReset idx=17 (.data+0xb57c), idx=18 (.data+0xb5f4), idx=20 (.data+0xb6e4) */
static const u32 ecnt_rxfltr_ghs_17_coef[30] = {
	0x000fe72cU, 0xfff811c6U, 0x0000bc6aU, 0xffff44dbU, 0x00005e35U, 0x000fc5b2U,
	0xfff835dcU, 0x0000bc6aU, 0xffff45ceU, 0x00005e35U, 0x000fac83U, 0xfff8520eU,
	0x0000bc6aU, 0xffff528eU, 0x00005e35U, 0x003f38daU, 0xffe07111U, 0x003ae148U,
	0xffc54c2dU, 0x001d70a4U, 0x003d73ecU, 0xffe21d93U, 0x003ae148U, 0xffc53b35U,
	0x001d70a4U, 0x00378b43U, 0xffe7a5e5U, 0x003ae148U, 0xffc52341U, 0x001d70a4U,
};

static const u32 ecnt_rxfltr_ghs_18_coef[30] = {
	0x000f733cU, 0xfff83ba8U, 0x0000d917U, 0xffff3770U, 0x00006c8bU, 0x000f1c19U,
	0xfff8b1afU, 0x0000d917U, 0xffff430eU, 0x00006c8bU, 0x000ee48aU, 0xfff90b69U,
	0x0000d917U, 0xffffb4a7U, 0x00006c8bU, 0x003f3897U, 0xffe07bbeU, 0x003ccccdU,
	0xffc352c4U, 0x001e6666U, 0x003d5f2aU, 0xffe239efU, 0x003ccccdU, 0xffc34615U,
	0x001e6666U, 0x00376962U, 0xffe7c5d9U, 0x003ccccdU, 0xffc3360cU, 0x001e6666U,
};

static const u32 ecnt_rxfltr_ghs_20_coef[30] = {
	0x000f73a9U, 0xfff83b8bU, 0x0000d0e5U, 0xffff3ef2U, 0x00006873U, 0x000f1c9fU,
	0xfff8b15aU, 0x0000d0e5U, 0xffff4a16U, 0x00006873U, 0x000ee517U, 0xfff90aecU,
	0x0000d0e5U, 0xffffb723U, 0x00006873U, 0x003e34a6U, 0xffe0db39U, 0x003851ecU,
	0xffc80baeU, 0x001c28f6U, 0x003ae5f1U, 0xffe3dae1U, 0x003851ecU, 0xffc7e61dU,
	0x001c28f6U, 0x00311a06U, 0xffec8a99U, 0x003851ecU, 0xffc7b688U, 0x001c28f6U,
};

int ecnt_vdsl_hw_apply_rxfltr_idx(struct ecnt_dmt_hw *hw, u8 idx, u16 gain)
{
	const u32 *tbl;
	size_t i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	switch (idx) {
	case 17:
		tbl = ecnt_rxfltr_ghs_17_coef;
		break;
	case 18:
		tbl = ecnt_rxfltr_ghs_18_coef;
		break;
	case 19:
		tbl = ecnt_rxfltr_ghs_19_coef;
		break;
	case 20:
		tbl = ecnt_rxfltr_ghs_20_coef;
		break;
	default:
		return -EINVAL;
	}

	iowrite8(1U, hw->dmt_base + 0x08c3);
	iowrite16(gain, hw->dmt_base + 0x08c6);
	for (i = 0; i < 30; i++) {
		iowrite8((u8)i, hw->dmt_base + 0x08cb);
		iowrite32(tbl[i], hw->dmt_base + 0x08cc);
	}
	iowrite8(0U, hw->dmt_base + 0x08c3);
	return 0;
}

/*
 * M16.0: HwAfeA60928SetDslMode disassembly'sinde dogrulanan dijital AFE kontrol bitleri
 *   0x08c0 = HwAfeSetDnsamp2xBypassEnable(1)
 *   0x0806 = HwAfeSetUpAdcFifo35to140Enable(1)
 *   0x086b = HwAfeSetRgAdcFifoSwRstEnable(1 -> 0)
 *   0x0805 = HwAfeSetUpAdcFifoEnable(1)
 *   0x0873 = HwAfeSetDacRstCtrlEnable(1)
 */
int ecnt_vdsl_hw_apply_afe_mode_bits(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1U, hw->dmt_base + 0x08c0);
	iowrite8(1U, hw->dmt_base + 0x0806);
	iowrite8(1U, hw->dmt_base + 0x086b);
	iowrite8(0U, hw->dmt_base + 0x086b);
	iowrite8(1U, hw->dmt_base + 0x0805);
	iowrite8(1U, hw->dmt_base + 0x0873);
	return 0;
}

/* HwRxFltrSyncClrBit(1->0): clip/ovfl yapiskan sayaclarini temizle (+0x08c3) */
int ecnt_vdsl_hw_clear_rx_sticky(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1U, hw->dmt_base + ECNT_DMT_RXFLTR_CTRL_W + 3);
	iowrite8(0U, hw->dmt_base + ECNT_DMT_RXFLTR_CTRL_W + 3);
	return 0;
}

/* HwRxFltrSetGain(gain): +0x08c6 u16 + yapiskan sayac temizligi */
int ecnt_vdsl_hw_set_rx_gain(struct ecnt_dmt_hw *hw, u16 gain)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite16(gain, hw->dmt_base + ECNT_DMT_RXFLTR_GAIN_W + 2);
	return ecnt_vdsl_hw_clear_rx_sticky(hw);
}

/*
 * M18.0: HwTxFltrReset(idx=1, len=85) - tc3162_dmt.ko (.data+0xaca8)
 * GhsHwFilterReset VDSL2/G.994.1 TX IIR+FIR katsayilari
 */
static const u32 ecnt_txfltr_ghs_1_coef[85] = {
	0x01edc5a8U, 0xff0db981U, 0x01b33333U, 0xfe4ccccfU, 0x00d99999U, 0x01af4d80U, 0xff470abbU, 0x01e5c4e8U,
	0xfe1a3b18U, 0x00f2e274U, 0x01625d5aU, 0xff110d07U, 0x001c28f6U, 0x001bd414U, 0x000dc091U, 0x016ba453U,
	0xff2f5accU, 0x001c28f6U, 0x001c2635U, 0x000e12baU, 0x0186b3f3U, 0xff472691U, 0x001c28f6U, 0x001c7dd6U,
	0x000e6a63U, 0x019d22faU, 0xff54d02cU, 0x001c28f6U, 0x001c2bb9U, 0x000e163eU, 0x001ecc96U, 0xfff0962dU,
	0x00001d7eU, 0x00001d5eU, 0x00000e9fU, 0x001e1555U, 0xfff18f26U, 0x00002e14U, 0x00002e14U, 0x0000170aU,
	0x001dc8adU, 0xfff219adU, 0x00004444U, 0x0000448eU, 0x0000226cU, 0xfff00001U, 0x00000000U, 0x00010000U,
	0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U,
	0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U,
	0x00000000U, 0xfffffffcU, 0xffffffd9U, 0xffffffbaU, 0xffffffe7U, 0x0000007dU, 0x0000010bU, 0x000000b1U,
	0xffffff1cU, 0xfffffd65U, 0xfffffdaaU, 0x000000faU, 0x0000054cU, 0x00000615U, 0x0000002bU, 0xfffff63eU,
	0xfffff138U, 0xfffffaa9U, 0x00001486U, 0x00003522U, 0x00004bd6U,
};

int ecnt_vdsl_hw_clear_tx_sticky(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1U, hw->dmt_base + 0x0883);
	iowrite8(0U, hw->dmt_base + 0x0883);
	return 0;
}

int ecnt_vdsl_hw_set_txfltr_allpass(struct ecnt_dmt_hw *hw, bool allpass, bool upsample)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(allpass ? 1U : 0U, hw->dmt_base + 0x0881);
	iowrite8(upsample ? 1U : 0U, hw->dmt_base + 0x0882);
	return 0;
}

int ecnt_vdsl_hw_apply_txfltr_ghs_1(struct ecnt_dmt_hw *hw, u32 gain, u32 pwr_gain)
{
	size_t i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0U, hw->dmt_base + 0x0880); /* DoutScale = 0 */
	iowrite8(0U, hw->dmt_base + 0x0881); /* AllPass = 0 (filtre aktif) */
	iowrite8(0U, hw->dmt_base + 0x0882); /* UpSample = 0 */
	iowrite8(1U, hw->dmt_base + 0x0883); /* TxFltrReset = 1 */
	iowrite32(gain, hw->dmt_base + 0x0888);
	for (i = 0; i < ARRAY_SIZE(ecnt_txfltr_ghs_1_coef); i++) {
		iowrite8((u8)i, hw->dmt_base + 0x088f);
		iowrite32(ecnt_txfltr_ghs_1_coef[i], hw->dmt_base + 0x0890);
	}
	iowrite8(0U, hw->dmt_base + 0x0883); /* TxFltrReset = 0 */
	iowrite32(pwr_gain, hw->dmt_base + 0x0898);
	return 0;
}

/*
 * M23: HwTxFltrReset(idx=11, len=85) - tc3162_dmt.ko (.data+0xc594)
 * GhsHwFilterReset (s1[21322]==112, s3[929]==1, VDSL2/G.994.1) gercek katsayilari.
 * Not: TxFltr[1] (.data+0xaca8) ile 51/85 kelime farklidir!
 */
static const u32 ecnt_txfltr_ghs_11_coef[85] = {
	0x01edc5a8U, 0xff0db981U, 0x01b33333U, 0xfe4ccccfU, 0x00d99999U, 0x01af4d80U, 0xff470abbU, 0x01e5c4e8U,
	0xfe1a3b18U, 0x00f2e274U, 0x0163400aU, 0xff11024aU, 0x00154c98U, 0x00150c65U, 0x000a66d4U, 0x016c5fb7U,
	0xff2f3c33U, 0x002147aeU, 0x0021446dU, 0x0010a1c4U, 0x0187358eU, 0xff46f531U, 0x00154c98U, 0x00158ccbU,
	0x000ae746U, 0x019d7839U, 0xff5491f5U, 0x002147aeU, 0x00214af2U, 0x0010a5edU, 0x001c7b9bU, 0xfff12132U,
	0x00001d7eU, 0x00001d64U, 0x00000ea6U, 0x001baf3cU, 0xfff2f33aU, 0x00002e14U, 0x00002e14U, 0x0000170aU,
	0x001b9b56U, 0xfff3f402U, 0x00001d7eU, 0x00001d97U, 0x00000ed8U, 0xffffb44bU, 0xfff0fc41U, 0x00087b46U,
	0x00028150U, 0x00043da3U, 0x00028d07U, 0xfff364a4U, 0x000d409dU, 0x000544c1U, 0x0006a04fU, 0x000890aaU,
	0xfff71099U, 0x00087b46U, 0x0005631eU, 0x00043da3U, 0x000f6748U, 0xfffaf911U, 0x000d409dU, 0x000c75feU,
	0x0006a04fU, 0xfffffffcU, 0xffffffd9U, 0xffffffbaU, 0xffffffe7U, 0x0000007dU, 0x0000010bU, 0x000000b1U,
	0xffffff1cU, 0xfffffd65U, 0xfffffdaaU, 0x000000faU, 0x0000054cU, 0x00000615U, 0x0000002bU, 0xfffff63eU,
	0xfffff138U, 0xfffffaa9U, 0x00001486U, 0x00003522U, 0x00004bd6U,
};

int ecnt_vdsl_hw_apply_txfltr_ghs_11(struct ecnt_dmt_hw *hw, u32 gain, u32 pwr_gain)
{
	size_t i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(0U, hw->dmt_base + 0x0881); /* AllPass = 0 (filtre aktif) */
	iowrite8(0U, hw->dmt_base + 0x0882); /* UpSample = 0 */
	iowrite8(1U, hw->dmt_base + 0x0883); /* TxFltrReset = 1 */
	iowrite32(gain, hw->dmt_base + 0x0888);
	for (i = 0; i < ARRAY_SIZE(ecnt_txfltr_ghs_11_coef); i++) {
		iowrite8((u8)i, hw->dmt_base + 0x088f);
		iowrite32(ecnt_txfltr_ghs_11_coef[i], hw->dmt_base + 0x0890);
	}
	iowrite8(0U, hw->dmt_base + 0x0883); /* TxFltrReset = 0 */
	iowrite32(pwr_gain, hw->dmt_base + 0x0898);
	iowrite8(0U, hw->dmt_base + 0x0880); /* DoutScale = 0 (GhsHwFilterReset sirasi) */
	return 0;
}


/*
 * M30: Stok HwDiagReadDiagRam(seq_idx) karsiligi (0x0c3a u16 -> 0x0c3c u32).
 * VDSL2 17a DiagMode=4 (FFT cikis guc spektrumu) altinda ton seq 0..2917 okur.
 */
u32 ecnt_vdsl_hw_read_diag_ram(struct ecnt_dmt_hw *hw, u16 seq_idx)
{
	if (!hw || !hw->dmt_base)
		return 0U;
	if (seq_idx > 2917U)
		seq_idx = 2917U;
	iowrite16(seq_idx, hw->dmt_base + 0x0c3a);
	udelay(5);
	return ioread32(hw->dmt_base + 0x0c3c);
}

/*
 * M30: ITU-T G.994.1 R-QUIETHS (C-GALF2) sonrasi VDSL2 17a R-P-QUIET1 gecisi.
 * Stok Vdsl2HwAfeReset + Vdsl2HwDmtReset + Vdsl2RQuiet1(DiagMode=4) ve canli
 * EN751221/EN7556 17a Showtime fotografina (showtime_live_snap.txt) birebir uyar.
 */
int ecnt_vdsl_hw_enter_17a_quiet1(struct ecnt_dmt_hw *hw,
				  u8 *p10_diff, u32 *p5d_ok, u32 *p5d_err)
{
	int rc;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* 1. G.994.1 kesmelerini, PLL/RFI/Window yollarini temizce durdur */
	ecnt_hal_set_int_mask_all(hw, false);
	iowrite8(0U, hw->dmt_base + 0x0ac3); /* HwPll(0) */
	iowrite8(0U, hw->dmt_base + 0x0ac2); /* HwPllHoldOver(0) */
	iowrite8(0U, hw->dmt_base + 0x0600); /* HwRfiEnable(0) */
	iowrite8(0U, hw->dmt_base + 0x0784); /* HwRxWindowActive(0) */

	/* 2. AFE -> VDSL2 17a (17.664 MHz AAF, Showtime kopru + EN7556 page=0x5d) */
	rc = ecnt_afe_apply_full_vdsl_bridge(hw, p10_diff);
	if (rc)
		return rc;
	rc = ecnt_afe_init_en7556_full_showtime(hw, p5d_ok, p5d_err);
	if (rc)
		return rc;
	ecnt_afe_enable_datapath(hw);
	msleep(12); /* Vdsl2HwAfeReset: delay1ms(12) */

	/* 3. DMT SYS -> VDSL2 17a 4096-pt FFT/IFFT (birebir stok sb/sh/sw genislikleri!) */
	iowrite32(0x00070005U, hw->dmt_base + 0x0014); /* TxIdft=7, Annex=0(B/998), xDSLMode=5(VDSL2) */
	msleep(1);
	iowrite32(0x00000700U, hw->dmt_base + 0x0018); /* RxFft=4096, RxIdft=7, TxIfft=4096 */
	iowrite16(0U, hw->dmt_base + 0x0024);          /* HwSysSetRxBeta(0) -> sh */
	ecnt_vdsl_hw_apply_17a_timing(hw);             /* TxCp/Cs=320/320, RxCp/Ce=640/0 -> sh */
	ecnt_vdsl_hw_init_rx_feq_tbl_17a(hw);          /* M32/M35r: 32 SOC tonu (c20+c24) + 20 Synchro */
	iowrite8(1U, hw->dmt_base + 0x0c29U);          /* HwDiagSetRvbMatchType(1) -> sb */
	iowrite16(5U, hw->dmt_base + 0x0c2aU);         /* HwDiagSetErrThresh(5) -> sh */
	ecnt_vdsl_hw_apply_17a_rx_tx_bands(hw);        /* M31/M35r: DS1/DS2/DS3 + US1/US2 + RxTotal=2740 */

	/* 4. 4096-pt FFT/IFFT scaling + TEQ/FEQ/Window/RFI/PLL hatti (birebir stok sb/sh/sw!) */
	ecnt_vdsl_hw_apply_rx_pipeline_17a(hw);
	iowrite8(1U, hw->dmt_base + 0x07a7U);          /* HwRxWindowUpdateCeSw(1) - 0x07a4 sonrasi */
	/* HwTeqReset (tc3162_dmt.asm): 0x090b=1, 0x0921..0x0923=0 (Showtime'dan kalan 0x003f003f temizle!) */
	iowrite8(1U, hw->dmt_base + 0x090bU);
	iowrite8(0U, hw->dmt_base + 0x0921U);
	iowrite8(0U, hw->dmt_base + 0x0922U);
	iowrite8(0U, hw->dmt_base + 0x0923U);
	iowrite8(1U, hw->dmt_base + 0x092aU);
	iowrite8(0U, hw->dmt_base + 0x092bU);
	iowrite16(0x1000U, hw->dmt_base + 0x092cU);
	iowrite8(1U, hw->dmt_base + 0x092fU);
	iowrite32(0U, hw->dmt_base + 0x0a00U);         /* HwFeqReset: AutoTrnPatGen = 0 */
	iowrite32(0U, hw->dmt_base + 0x0a04U);
	iowrite32(0U, hw->dmt_base + 0x0a08U);
	iowrite32(0U, hw->dmt_base + 0x0a0cU);
	iowrite32(0U, hw->dmt_base + 0x0a10U);
	iowrite8(0U, hw->dmt_base + 0x0a29U);          /* HwFeqSetPilotNum(0) -> sb */
	iowrite8(0U, hw->dmt_base + 0x0a2bU);          /* HwFeqPllActFeqFilt(0) -> sb */
	iowrite16(64U, hw->dmt_base + 0x0a2eU);        /* HwFeqSetPilot1Index(64) -> sh */
	iowrite8(4U, hw->dmt_base + 0x0a37U);          /* HwFeqSetUThreshold(4) -> sb */
	iowrite8(0U, hw->dmt_base + 0x0a35U);          /* HwFeqSetStepSize(0,0) -> sb */
	iowrite8(0U, hw->dmt_base + 0x0a36U);
	iowrite16(64U, hw->dmt_base + 0x0a3eU);        /* HwFeqWatchToneCtrl1(64, 1) -> sh + sb */
	iowrite8(1U, hw->dmt_base + 0x0a3dU);
	iowrite16(64U, hw->dmt_base + 0x0a42U);        /* HwFeqWatchToneCtrl2(64, 0) -> sh + sb */
	iowrite8(0U, hw->dmt_base + 0x0a41U);
	iowrite16(65U, hw->dmt_base + 0x0a46U);        /* HwFeqWatchToneCtrl3(65, 1) -> sh + sb */
	iowrite8(1U, hw->dmt_base + 0x0a45U);
	iowrite16(65U, hw->dmt_base + 0x0a4aU);        /* HwFeqWatchToneCtrl4(65, 0) -> sh + sb */
	iowrite8(0U, hw->dmt_base + 0x0a49U);
	iowrite32(0x00000108U, hw->dmt_base + 0x0a5cU);/* HwFeqSetRvbPrbs(0x108, 9) -> sw + sb */
	iowrite8(9U, hw->dmt_base + 0x0a63U);
	iowrite32(0x00000500U, hw->dmt_base + 0x0a64U);/* HwFeqSetMedPrbs(0x500, 11) -> sw + sb */
	iowrite8(11U, hw->dmt_base + 0x0a6bU);
	iowrite32(0x00000500U, hw->dmt_base + 0x0a6cU);/* HwFeqSetGenericScramb(0x500) -> sw */
	iowrite16(20U, hw->dmt_base + 0x0a14U);        /* HwFeqTrnCycleCnt(20, 20) -> sh */
	iowrite16(20U, hw->dmt_base + 0x0a16U);
	iowrite32(0x0000ccccU, hw->dmt_base + 0x0a18U);

	/* 5. VDSL2 17a TxFltr(idx=11) + RxFltr(idx=19, gain=0x1000, M35r stok!) */
	ecnt_vdsl_hw_apply_txfltr_ghs_11(hw, 0x000caddcU, 0x00800000U);
	ecnt_vdsl_hw_apply_rxfltr_idx(hw, 19U, 0x1000U);
	iowrite8(0U, hw->dmt_base + 0x08c0);

	/* M35r stok CD1 (m35r_stock_xray): G.994.1'den kalan SymGen PRBS/Med/RepSym + AFE 0x0800 temizle! */
	iowrite32(0x00000500U, hw->dmt_base + 0x051cU); /* HwSymGenGenericPrbs(0x0500, 11) -> sw */
	iowrite32(0x0000000bU, hw->dmt_base + 0x0520U);
	iowrite32(0x00420000U, hw->dmt_base + 0x0524U); /* HwSymGenGenericMed(0x00420000, 23) -> sw */
	iowrite32(0x00000017U, hw->dmt_base + 0x0528U);
	iowrite8(3U, hw->dmt_base + 0x0533U);           /* HwSymGenRepSym(3) -> sb */
	iowrite8(1U, hw->dmt_base + 0x0800U);           /* HwAfeSetTxUpShiftFactor(1) -> sb (0800=01000001) */

	/* 6. R-P-QUIET1 sessiz TX (4095 sembol) - calisan m35m ile birebir */
	ecnt_hal_symgen_clr_fifo(hw);
	ecnt_hal_symgen_flush_data_fifo(hw);
	ecnt_ghs_hw_tx_quiet(hw, 4095U);

	/* 7. Vdsl2RQuiet1 DiagRAM spektrum modu: DiagMode=4 (FFT guc), AvgSel=0, FeqPat=8 */
	iowrite32(0x00000000U, hw->dmt_base + 0x0c00);
	iowrite32(0x00000000U, hw->dmt_base + 0x0c08);
	iowrite8(0U, hw->dmt_base + 0x0c38); /* HwDiagSetAvgFactorSel(0) */
	iowrite8(4U, hw->dmt_base + 0x0c39); /* HwDiagSetDiagMode(4) */
	iowrite8(8U, hw->dmt_base + 0x0a0b); /* HwFeqTrnPatGen(8) */
	return 0;
}

/*
 * M31: Vdsl2HwRxBandReset (0x0e80..0x0efe) + Vdsl2HwTxBandReset (0x0e00..0x0e7e)
 * Profil 17a Annex B (998ADE17, US0=0):
 *   RX DS1: 32..859   (828 ton)
 *   RX DS2: 1216..1961 (746 ton, cum=1574)
 *   RX DS3: 2793..3959 (1167 ton, cum=2741)
 *   TX US1: 871..1205  (335 ton)
 *   TX US2: 1972..2782 (811 ton, cum=1146)
 */
int ecnt_vdsl_hw_apply_17a_rx_tx_bands(struct ecnt_dmt_hw *hw)
{
	u32 i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* Tum 16 TX/RX bant slotunu ve 15 kumulatif ton sayacini sifirla */
	for (i = 0; i < 16U; i++) {
		iowrite32(0U, hw->dmt_base + 0x0e00U + i * 4U);
		iowrite32(0U, hw->dmt_base + 0x0e80U + i * 4U);
	}
	for (i = 0; i < 15U; i++) {
		iowrite16(0U, hw->dmt_base + 0x0e46U + i * 4U);
		iowrite16(0U, hw->dmt_base + 0x0ec6U + i * 4U);
	}

	/* RX DS1/DS2/DS3 */
	iowrite16(32U,   hw->dmt_base + 0x0e82U);
	iowrite16(859U,  hw->dmt_base + 0x0e80U);
	iowrite16(828U,  hw->dmt_base + 0x0ec6U);

	iowrite16(1216U, hw->dmt_base + 0x0e86U);
	iowrite16(1961U, hw->dmt_base + 0x0e84U);
	iowrite16(1574U, hw->dmt_base + 0x0ecaU);

	iowrite16(2793U, hw->dmt_base + 0x0e8aU);
	iowrite16(3958U, hw->dmt_base + 0x0e88U);
	iowrite16(2740U, hw->dmt_base + 0x0eceU);

	/* TX US1/US2 */
	iowrite16(871U,  hw->dmt_base + 0x0e02U);
	iowrite16(1205U, hw->dmt_base + 0x0e00U);
	iowrite16(335U,  hw->dmt_base + 0x0e46U);

	iowrite16(1972U, hw->dmt_base + 0x0e06U);
	iowrite16(2782U, hw->dmt_base + 0x0e04U);
	iowrite16(1146U, hw->dmt_base + 0x0e4aU);

	/* M35r stok: HwSysSetRxTotalToneNum(2740=0x0ab4) + HwSysSetTxTotalToneNum(1146=0x047a) */
	iowrite16(2740U, hw->dmt_base + 0x001cU);
	iowrite16(1146U, hw->dmt_base + 0x001eU);
	iowrite8(1U, hw->dmt_base + 0x0023U);
	return 0;
}

/* M31: Stok HwDiagGetRxMsgData (0x0c20, 0x0c24 -> 8 bayt SOC RX) */
void ecnt_vdsl_hw_read_soc_rx8(const struct ecnt_dmt_hw *hw, u8 out[8])
{
	u32 w0, w1;

	if (!hw || !hw->dmt_base || !out)
		return;
	w0 = ioread32(hw->dmt_base + 0x0c20U);
	w1 = ioread32(hw->dmt_base + 0x0c24U);
	out[0] = (u8)(w0 & 0xffU);
	out[1] = (u8)((w0 >> 8) & 0xffU);
	out[2] = (u8)((w0 >> 16) & 0xffU);
	out[3] = (u8)((w0 >> 24) & 0xffU);
	out[4] = (u8)(w1 & 0xffU);
	out[5] = (u8)((w1 >> 8) & 0xffU);
	out[6] = (u8)((w1 >> 16) & 0xffU);
	out[7] = (u8)((w1 >> 24) & 0xffU);
}

/* M34b: Stok Vdsl2RQuiet1 TEQ Channel Delay Calc (0x0905=0, 0x0903=1 -> 0x094a==0 -> 0x0903=0) */
int ecnt_vdsl_hw_run_teq_chdly(struct ecnt_dmt_hw *hw, u8 *out_fsm, u32 *out_chdly)
{
	int k;
	u8 fsm = 0xffU;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1U, hw->dmt_base + 0x0905U); /* HwTeqNegChdlyAddCe(1) -> stok m35r_stock_xray 0904=00010000 */
	iowrite8(0U, hw->dmt_base + 0x0901U); /* HwTeqFiltering(0) */
	iowrite8(0U, hw->dmt_base + 0x0902U); /* HwTeqTraining(0) */
	iowrite8(1U, hw->dmt_base + 0x0903U); /* HwTeqChdlyCalc(1) */
	msleep(5);
	for (k = 0; k < 50; k++) {
		fsm = ioread8(hw->dmt_base + 0x094aU); /* HwTeqGetChDlyFsmState */
		if (fsm == 0U)
			break;
		msleep(2);
	}
	if (out_fsm)
		*out_fsm = fsm;
	if (out_chdly)
		*out_chdly = ioread32(hw->dmt_base + ECNT_DMT_TEQ_REAL_CHDLY_IDX);
	iowrite8(0U, hw->dmt_base + 0x0903U); /* HwTeqChdlyCalc(0) */
	return 0;
}

/* M34b: Stok Vdsl2RQuiet1 + Vdsl2RChannelDiscovery1 FEQ/MedPrbs/OpMode=2->1 + Pilot + PLL */
int ecnt_vdsl_hw_train_cd1_feq_pat(struct ecnt_dmt_hw *hw, u16 pilot_tone, u8 trn_pat)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* 1. MedPrbs(0x0500, 11) + FEQ kontrol + Pilot=128 (CD1 Pilots A[0]) */
	iowrite32(0x00000500U, hw->dmt_base + 0x0a64U); /* HwFeqSetMedPrbs(0x0500, 11) */
	iowrite8(11U, hw->dmt_base + 0x0a6bU);
	iowrite32(0U, hw->dmt_base + 0x0a00U);
	iowrite32(0U, hw->dmt_base + 0x0a04U);
	iowrite32(0U, hw->dmt_base + 0x0a08U);
	iowrite32(0U, hw->dmt_base + 0x0a0cU);
	iowrite32(0U, hw->dmt_base + 0x0a10U);
	iowrite8(1U, hw->dmt_base + 0x0a01U);      /* HwFeqAutoTrnPatGen(1) */
	iowrite8(1U, hw->dmt_base + 0x0a2bU);      /* HwFeqPllActFeqFilt(1) (0x0a2b!) */
	iowrite8(4U, hw->dmt_base + 0x0a37U);      /* HwFeqSetUThreshold(4) */
	iowrite8(0U, hw->dmt_base + 0x0a35U);      /* HwFeqSetStepSize(0, 0) */
	iowrite8(0U, hw->dmt_base + 0x0a36U);
	iowrite8(0U, hw->dmt_base + 0x0a29U);      /* HwFeqSetPilotNum(0) -> 1 pilot */
	iowrite16(pilot_tone, hw->dmt_base + 0x0a2eU); /* Pilot1 = 128 (CD1) */
	iowrite8(trn_pat, hw->dmt_base + 0x0a0bU); /* HwFeqTrnPatGen(4=CD1 / 8=SOC) */

	/* 2. Asama A (Training): OpMode=2 + InitFeqCoeffStepSizeRam(1) + UCalc(1) */
	iowrite8(2U, hw->dmt_base + 0x0a0fU);      /* HwFeqSetOpMode(0x0700, 2) */
	iowrite8(2U, hw->dmt_base + 0x0a0eU);      /* HwFeqSetOpMode(0x3000, 2) */
	iowrite8(1U, hw->dmt_base + 0x0a05U);      /* HwFeqInitFeqCoeffStepSizeRam(1) */
	iowrite8(1U, hw->dmt_base + 0x0a06U);      /* HwFeqUCalc(1, 0x3000) */
	iowrite8(1U, hw->dmt_base + 0x0a07U);      /* HwFeqUCalc(1, 0x0700) */
	msleep(15);                                /* ~60 sembol FEQ baslangic yakinsamasi */
	iowrite8(0U, hw->dmt_base + 0x0a05U);      /* HwFeqInitFeqCoeffStepSizeRam(0) */
	iowrite8(0U, hw->dmt_base + 0x0a06U);      /* HwFeqUCalc(0, 0x3000) */
	iowrite8(0U, hw->dmt_base + 0x0a07U);      /* HwFeqUCalc(0, 0x0700) */
	msleep(15);

	/* 3. Asama B (CD1 SOC Demod): OpMode=1 (Vdsl2RChannelDiscovery1 +0xe50/+0x1168) */
	iowrite8(1U, hw->dmt_base + 0x0a0fU);      /* HwFeqSetOpMode(0x0700, 1) */
	iowrite8(1U, hw->dmt_base + 0x0a0eU);      /* HwFeqSetOpMode(0x3000, 1) */
	iowrite8(0U, hw->dmt_base + 0x0c38U);      /* HwDiagSetAvgFactorSel(0) */
	iowrite8(0U, hw->dmt_base + 0x0c39U);      /* HwDiagSetDiagMode(0) */
	iowrite8(0U, hw->dmt_base + 0x0ac2U);      /* HwPllHoldOver(0) */
	iowrite8(1U, hw->dmt_base + 0x0ac3U);      /* HwPll(1) */
	return 0;
}

int ecnt_vdsl_hw_enable_cd1_feq_pll(struct ecnt_dmt_hw *hw, u16 pilot_tone)
{
	return ecnt_vdsl_hw_train_cd1_feq_pat(hw, pilot_tone, 4U);
}

/*
 * M32: Stok Vdsl2HwRxReset -> HwFeqRxTblWrite (DMT_BASE + 0x8000, 2912 girdi).
 * Profil 17a DS1(32..859) + DS2(1216..1961) + DS3(2793..3959) = 2741 ton:
 *   bit[31]    = 1 (carrier / SOC aktif)
 *   bit[30:16] = 0x1000 (birim RX kazanci)
 *   bit[15:12] = 2 (4-QAM Discovery/SOC)
 *   bit[11:0]  = tone_idx (0..4095)
 */
/* M35r: Stok Vdsl2RxSocMsgIdxSelect -> 16 c20 tonu (4 kopya) + 16 c24 tonu (2x8) = 32 SOC tonu */
static bool ecnt_vdsl_is_cd1_soc_tone(u16 tone)
{
	static const u16 soc32[32] = {
		101U, 103U, 105U, 107U,
		111U, 113U, 115U, 117U,
		131U, 133U, 135U, 137U,
		151U, 153U, 155U, 157U,
		171U, 172U, 173U, 174U, 176U, 177U, 178U, 179U,
		181U, 182U, 183U, 184U, 186U, 187U, 188U, 189U,
	};
	size_t i;

	for (i = 0; i < ARRAY_SIZE(soc32); i++) {
		if (soc32[i] == tone)
			return true;
	}
	return false;
}

static bool ecnt_vdsl_is_cd1_sync_tone(u16 tone)
{
	return (tone >= 301U && tone <= 310U) || (tone >= 351U && tone <= 360U);
}

int ecnt_vdsl_hw_init_rx_feq_tbl_17a(struct ecnt_dmt_hw *hw)
{
	u32 seq;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* Vdsl2HwRxReset -> HwFeqRxTblWrite(page=0): 32 SOC tonu (bit[15:12]=8) + 20 Synchro tonu (bit[31]=1) */
	iowrite8(0U, hw->dmt_base + 0x0a7bU);
	for (seq = 0; seq < 2912U; seq++) {
		u16 tone = 0U;
		u32 val = 0U;

		if (seq < 828U)
			tone = (u16)(32U + seq);
		else if (seq < 1574U)
			tone = (u16)(1216U + (seq - 828U));
		else if (seq < 2740U)
			tone = (u16)(2793U + (seq - 1574U));

		if (tone) {
			val = (0x1000U << 16) | (u32)(tone & 0x0fffU);
			if (ecnt_vdsl_is_cd1_soc_tone(tone))
				val |= (8U << 12); /* 32 ton x 2 bit = 64 bit -> 0x0c20/0x0c24 SOC RX */
			if (ecnt_vdsl_is_cd1_sync_tone(tone))
				val |= BIT(31);    /* 20 Synchro/RVB dedektor tonu */
		}
		iowrite8(0U, hw->dmt_base + 0x0a7aU);
		iowrite32(val, hw->dmt_base + 0x8000U + seq * 4U);
	}
	return 0;
}

/*
 * M35: Stok Vdsl2HwTxModParaReset + Vdsl2HwTxReset + HwAfeSetDacRstCtrlEnable(0).
 * US1 (871..1205, 335 ton) + US2 (1972..2782, 811 ton) = 1146 ton DMT+0xc000 tablosuna yazilir.
 */
int ecnt_vdsl_hw_init_tx_cd1_17a(struct ecnt_dmt_hw *hw, u16 linear_gain, u8 gain_exp)
{
	u16 exp_gain;
	u32 i, n = 0U;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* M35r stok CD1: TxCp=320, TxCs=320 (0x01400140), TxIdft=7, TxBeta=0, DoutScale=4 */
	iowrite16(320U, hw->dmt_base + 0x002aU);
	iowrite16(320U, hw->dmt_base + 0x0028U);
	iowrite8(7U, hw->dmt_base + 0x0015U);
	iowrite8(0U, hw->dmt_base + 0x0027U);
	iowrite8(4U, hw->dmt_base + 0x0880U);

	/* TX bantlari ve toplam US ton sayisi (1146) guncel olsun */
	ecnt_vdsl_hw_apply_17a_rx_tx_bands(hw);

	/* M35r stok CD1: 0x0404 ve 0x0428 RO (yazilmaz); 0x0408/0x0410/0x0414 sb/sh yardimcilari */
	ecnt_vdsl_hw_write_qam_cfg(hw, 0x0000U, 0x0000U);
	ecnt_vdsl_hw_write_qam_gain_ctrl(hw, 1U, 0U, 0U);
	ecnt_vdsl_hw_write_qam_tcm(hw, 0U, 0x0000U);
	iowrite32(0x0016a09eU, hw->dmt_base + 0x0420U); /* HwQamSetRms4QamPwr */
	iowrite32(0x00000500U, hw->dmt_base + 0x051cU); /* HwSymGenGenericPrbs(0x0500, 11) */
	iowrite32(0x0000000bU, hw->dmt_base + 0x0520U);
	iowrite32(0x00420000U, hw->dmt_base + 0x0524U); /* HwSymGenGenericMed(0x00420000, 23) */
	iowrite32(0x00000017U, hw->dmt_base + 0x0528U);
	iowrite8(0U, hw->dmt_base + 0x0532U);          /* HwSymGenSendTwiceMode(0) */
	iowrite8(3U, hw->dmt_base + 0x0533U);          /* HwSymGenRepSym(3) - stok m35r_stock_xray 0530=00000003! */
	/* HwQamSetTxGainExp (0x0411) */
	iowrite8(gain_exp, hw->dmt_base + 0x0411U);

	/* HwQamTxTblWrite (DMT+0xc000, maks 2520 girdi): bits=0 (Discovery/Comb), gain=exp_gain */
	exp_gain = ecnt_vdsl2_qam_gain_to_exp(linear_gain);
	for (i = 871U; i <= 1205U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_gain << 16) | (i & 0x0fffU),
			  hw->dmt_base + 0xc000U + n * 4U);
	for (i = 1972U; i <= 2782U && n < 2520U; i++, n++)
		iowrite32(((u32)exp_gain << 16) | (i & 0x0fffU),
			  hw->dmt_base + 0xc000U + n * 4U);
	for (; n < 2520U; n++)
		iowrite32(0U, hw->dmt_base + 0xc000U + n * 4U);

	/* TX yapiskan bayrak temizligi + DAC reset serbest (HwAfeSetDacRstCtrlEnable(0)) */
	ecnt_vdsl_hw_clear_tx_sticky(hw);
	iowrite8(0U, hw->dmt_base + 0x0873U);
	return 0;
}

int ecnt_vdsl_hw_symgen_vdsl2_signal(struct ecnt_dmt_hw *hw, u8 state_type, u16 sym_len,
				     bool toggle_cp, bool toggle_ta,
				     u8 flags_29_30, bool toggle_pg)
{
	u32 cmd;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;
	if (ioread8(hw->dmt_base + 0x0507U) == 0U)
		return -EAGAIN;

	cmd = ecnt_vdsl2_symgen_cmd(state_type, sym_len, toggle_cp, toggle_ta,
				    flags_29_30, toggle_pg);
	iowrite32(cmd, hw->dmt_base + 0x0500U);
	return 0;
}

/* Stok HwSymGenVdsl2Synchro(): (20,5,cp) -> (19,5,0) -> (20,5,0) */
int ecnt_vdsl_hw_symgen_vdsl2_synchro(struct ecnt_dmt_hw *hw, bool toggle_cp)
{
	int rc;

	rc = ecnt_vdsl_hw_symgen_vdsl2_signal(hw, VDSL2_SYMGEN_ST_SYNCHRO_A, 5U,
					      toggle_cp, false, 0U, false);
	if (rc)
		return rc;
	rc = ecnt_vdsl_hw_symgen_vdsl2_signal(hw, VDSL2_SYMGEN_ST_SYNCHRO_B, 5U,
					      false, false, 0U, false);
	if (rc)
		return rc;
	return ecnt_vdsl_hw_symgen_vdsl2_signal(hw, VDSL2_SYMGEN_ST_SYNCHRO_A, 5U,
						false, false, 0U, false);
}

/* Stok Vdsl2TxSocSend(): DATA FIFO (0x0513) yaz + Signal(15, data_syms) + Signal(21, idle_syms) */
int ecnt_vdsl_hw_tx_soc_frame(struct ecnt_dmt_hw *hw, const u8 *hdlc_buf, u16 hdlc_len,
			      u16 data_syms, u16 idle_syms)
{
	u16 i;
	int rc;

	if (!hw || !hw->dmt_base || !hdlc_buf || hdlc_len == 0U)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;
	if (ioread16(hw->dmt_base + 0x051aU) < hdlc_len)
		return -ENOSPC;

	for (i = 0U; i < hdlc_len; i++)
		iowrite8(hdlc_buf[i], hw->dmt_base + 0x0513U);

	/* Stok R[017] 8180xxxx (ST=15, len=data_syms, ta=1, pg=1) + R[018] 81800295 (ST=21, len=idle_syms) */
	rc = ecnt_vdsl_hw_symgen_vdsl2_signal(hw, VDSL2_SYMGEN_ST_SOC_DATA, data_syms,
					      false, true, 0U, true);
	if (rc)
		return rc;
	if (idle_syms > 0U)
		return ecnt_vdsl_hw_symgen_vdsl2_signal(hw, VDSL2_SYMGEN_ST_CD1_IDLE, idle_syms,
							false, true, 0U, true);
	return 0;
}

/*
 * PBUS genislik-guvenli (sb/sh) ASM-birebir QAM, PLL ve VDSL2 IRQ maske yardimcilari.
 * BE MIPS32 duzeninde RO baytlara (+0x0410, +0x0414, +0x0ac8) dokunulmaz.
 */
void ecnt_vdsl_hw_write_qam_cfg(struct ecnt_dmt_hw *hw, u16 hi, u16 lo)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite16(lo, hw->dmt_base + 0x040aU);
	iowrite16(hi, hw->dmt_base + 0x0408U);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_write_qam_cfg);

void ecnt_vdsl_hw_write_qam_gain_ctrl(struct ecnt_dmt_hw *hw, u8 gain_exp,
				      u8 pl_first, u8 gain0_prbs)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite8(gain_exp, hw->dmt_base + 0x0411U);
	iowrite8(pl_first, hw->dmt_base + 0x0412U);
	iowrite8(gain0_prbs, hw->dmt_base + 0x0413U);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_write_qam_gain_ctrl);

void ecnt_vdsl_hw_write_qam_tcm(struct ecnt_dmt_hw *hw, u8 tcm_en, u16 tcm_param)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite16(tcm_param, hw->dmt_base + 0x0416U);
	iowrite8(tcm_en, hw->dmt_base + 0x0415U);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_write_qam_tcm);

void ecnt_vdsl_hw_write_pll_cfg(struct ecnt_dmt_hw *hw, u8 bit_mode,
				u8 fmt, u8 holdover, u8 en)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite8(bit_mode, hw->dmt_base + 0x0ac0U);
	iowrite8(fmt, hw->dmt_base + 0x0ac1U);
	iowrite8(holdover, hw->dmt_base + 0x0ac2U);
	iowrite8(en, hw->dmt_base + 0x0ac3U);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_write_pll_cfg);

void ecnt_vdsl_hw_write_pll_loop(struct ecnt_dmt_hw *hw, u8 test_mode, u8 kp, u8 ki)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite8(test_mode, hw->dmt_base + 0x0ac9U);
	iowrite8(kp, hw->dmt_base + 0x0acaU);
	iowrite8(ki, hw->dmt_base + 0x0acbU);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_write_pll_loop);

/* Stok VDSL2 CD1 X-Ray 0x01010100 (+0x000c..+0x000f) ve +0x0013=1 */
void ecnt_vdsl_hw_set_single_int_mask(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base || !hw->allow_hw_write)
		return;
	iowrite8(1U, hw->dmt_base + 0x000cU);
	iowrite8(1U, hw->dmt_base + 0x000dU);
	iowrite8(1U, hw->dmt_base + 0x000eU);
	iowrite8(0U, hw->dmt_base + 0x000fU);
	iowrite8(1U, hw->dmt_base + 0x0013U);
}
EXPORT_SYMBOL(ecnt_vdsl_hw_set_single_int_mask);
