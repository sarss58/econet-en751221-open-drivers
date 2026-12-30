/* SPDX-License-Identifier: GPL-2.0 */
/*
 * dmt_regs.h - EcoNet EN751221 VDSL2/ADSL2+ DMT donanim register sabitleri
 * Kaynak: salt okunur tc3162_dmt.ko disassembly analizi (M0/M1.5).
 */
#ifndef _ECONET_DMT_REGS_H_
#define _ECONET_DMT_REGS_H_

#include <linux/bits.h>

/* Fiziksel MMIO pencereleri */
#define ECNT_DMT_PHYS_BASE		0x1f900000UL
#define ECNT_DMT_PHYS_SIZE		0x00020000UL
#define ECNT_SCU_PHYS_BASE		0x1fb00000UL
#define ECNT_SCU_PHYS_SIZE		0x00001000UL
#define ECNT_PLL_PHYS_BASE		0x1fa20000UL
#define ECNT_PLL_PHYS_SIZE		0x00000200UL
#define ECNT_GDMA_PHYS_BASE		0x1fb30000UL
#define ECNT_GDMA_PHYS_SIZE		0x00000400UL
#define ECNT_CHIP_INFO_PHYS_BASE	0x1fbf8200UL
#define ECNT_CHIP_INFO_PHYS_SIZE	0x00000100UL
#define ECNT_CHIP_INFO_REG_214		0x0014	/* 0x1fbf8214: bit 6 (HwAfeA60928SetDslMode) */
#define ECNT_CHIP_INFO_REG_218		0x0018	/* 0x1fbf8218: bit 2 (HwAfeA60928SetDslMode) */

/* SoC SCU / Reset / Kristal / AFE Kontrol (0x1fb00000) */
#define ECNT_SCU_RST_CTRL1		0x0034	/* dmtBankSet -> 0x80050000 */
#define ECNT_SCU_DMT_BANK		0x0084	/* bit 0: DMT reset / bank */
#define ECNT_SCU_DMT_BANK_RST		BIT(0)
#define ECNT_SCU_STRAP_XTL		0x008c	/* getXtlSrc: bits [23:22] */
#define ECNT_SCU_XTL_SHIFT		22
#define ECNT_SCU_XTL_MASK		0x3U
#define ECNT_SCU_AFE_CTRL		0x0860	/* HwAfeA60928Read: clr bit25, set bit24 */
#define ECNT_SCU_AFE_CTRL_EN		BIT(24)
#define ECNT_SCU_AFE_CTRL_MODE		BIT(25)

/* SoC PLL (0x1fa20000) */
#define ECNT_PLL_ULJ_CTRL		0x012c	/* bit 24: HwSysSetControlUljPllMode */
#define ECNT_PLL_ULJ_MODE		BIT(24)
#define ECNT_PLL_FNPLL_STATUS		0x0130	/* bit 1: HwSysReadFnpllPwrOnDone */
#define ECNT_PLL_FNPLL_PWR_DONE		BIT(1)

/* DMT Sys blogu (0x1f900000) */
#define ECNT_DMT_SYS_VERSION		0x0000	/* HwSysGetVersion (BE bytes 0,1..2,3) */
#define ECNT_DMT_SYS_INT_STATUS		0x0004	/* HwSysGetIntStatus (bit 0..5) */
#define ECNT_DMT_SYS_INT_MASK6		0x3fU
#define ECNT_DMT_SYS_INT_MASK_A		0x000c	/* u8: HwSysSetDmtIntMask */
#define ECNT_DMT_SYS_INT_MASK_B		0x000d
#define ECNT_DMT_SYS_INT_MASK_C		0x000e
#define ECNT_DMT_SYS_INT_MASK_D		0x000f
#define ECNT_DMT_SYS_INT_MASK_E		0x0013
#define ECNT_DMT_SYS_MODE		0x0014	/* BE +0x17 (LSB): HwSysGetxDSLMode */
#define ECNT_DMT_SYS_XDSL_MODE_B	0x0017	/* u8: HwSysSetxDSLMode */
#define ECNT_DMT_SYS_FFT		0x0018	/* BE +0x19 RX FFT, +0x1b TX IFFT */
#define ECNT_DMT_SYS_RX_FFT_B		0x0019	/* u8: HwSysSetRxFftPoint */
#define ECNT_DMT_SYS_RX_IDFT_B		0x001a	/* u8: HwSysSetRxIdftPoint */
#define ECNT_DMT_SYS_TX_IFFT_B		0x001b	/* u8: HwSysSetTxIfftPoint */
#define ECNT_DMT_SYS_RST_TRIG_A		0x0030	/* HwSysReset: 0, 3, 3, 0 */
#define ECNT_DMT_SYS_RST_TRIG_B		0x0031
#define ECNT_DMT_SYS_RST_TRIG_C		0x0036
#define ECNT_DMT_SYS_RST_TRIG_D		0x0037
#define ECNT_DMT_SYS_LOOPBACK		0x0033	/* u8: HwSysLoopback */
#define ECNT_DMT_SYS_INT_WC		0x0056	/* u8: HwSysWcIsr (write-1-clear) */
#define ECNT_DMT_SYS_INT_CLR		0x0057	/* u8: HwSysSetClrIsr */
#define ECNT_DMT_SYS_TICK_CNT		0x0058	/* u32: canli DMT tick sayaci */
#define ECNT_DMT_SYS_ABIST_MODE_A	0x0081	/* u8: HwSysSetAbistMode */
#define ECNT_DMT_SYS_ABIST_MODE_B	0x0082
#define ECNT_DMT_SYS_ABIST_MODE_C	0x0083
#define ECNT_DMT_SYS_ABIST_TX_EN	0x0089	/* u8: HwSysSetAbistTxDmtEn */
#define ECNT_DMT_SYS_ABIST_RPT_0	0x0098	/* u32: HwSysGetAbistRpt[0] */
#define ECNT_DMT_SYS_ABIST_RPT_1	0x009c	/* u32: HwSysGetAbistRpt[1] */
#define ECNT_DMT_SYS_ABIST_RPT_2	0x00a0	/* u32: HwSysGetAbistRpt[2] */
#define ECNT_DMT_SYS_ABIST_STATUS	0x00b0	/* BE +0xb3 ABIST status */
#define ECNT_DMT_SYS_ABIST_STS_B	0x00b3	/* u8: HwSysGetAbistStatus */

/* DMT AFE datapath / FIFO kontrol (0x0800..0x0810, M3.2 Register Diff) */
#define ECNT_DMT_AFE_RUN		0x0800	/* 0x00000001 = run */
#define ECNT_DMT_AFE_FIFO_CFG		0x0804	/* 0x00010054 (+0x0805 UpAdcFifoEn=1) */
#define ECNT_DMT_AFE_CLK_CFG		0x0808	/* 0x1443070a clock/FIFO cfg */
#define ECNT_DMT_AFE_PATH_EN		0x080c	/* 0x00000101 TX/RX yolu enable */
#define ECNT_DMT_AFE_SW_RST		0x0810	/* 0 = reset serbest */

/* DMT AFE komut koprusu (0x1f900000) */
#define ECNT_DMT_AFE_CMD_TRIG		0x0812	/* u8: 1 = read trig, 0 = multi write */
#define ECNT_DMT_AFE_CMD_CNT		0x0813	/* u8: multi write count - 1 */
#define ECNT_DMT_AFE_CMD_STATUS		0x0814	/* bit 0: read done, bit 8: write done */
#define ECNT_DMT_AFE_CMD_RD_DONE	BIT(0)
#define ECNT_DMT_AFE_CMD_WR_DONE	BIT(8)
#define ECNT_DMT_AFE_CMD_RDATA		0x0818	/* u32: harici AFE okuma sonucu */
#define ECNT_DMT_AFE_CMD_WDATA0		0x081c	/* u32: multi-write slot 0 veri */
#define ECNT_DMT_AFE_CMD_ADDR		0x0820	/* u32: hedef harici AFE reg adresi (slot 0) */
#define ECNT_DMT_AFE_CMD_WDATA1		0x0824	/* u32: slot 1 veri */
#define ECNT_DMT_AFE_CMD_ADDR1		0x0828	/* u32: slot 1 adres */
#define ECNT_DMT_AFE_CMD_WDATA2		0x082c	/* u32: slot 2 veri */
#define ECNT_DMT_AFE_CMD_ADDR2		0x0830	/* u32: slot 2 adres */
#define ECNT_DMT_AFE_CMD_WDATA3		0x0834	/* u32: slot 3 veri */
#define ECNT_DMT_AFE_CMD_ADDR3		0x0838	/* u32: slot 3 adres */
#define ECNT_DMT_AFE_CMD_DIR_PAGE	0x0840	/* u32: +0x0842 dir, +0x0843 page */
#define ECNT_DMT_AFE_CMD_DIR		0x0842	/* u8: 0 = read, 1 = write */
#define ECNT_DMT_AFE_CMD_PAGE		0x0843	/* u8: 0x5d (harici seri AFE) */
#define ECNT_DMT_AFE_PAGE_INTERNAL	0x10U
#define ECNT_DMT_AFE_PAGE_EXT_SER	0x5dU
#define ECNT_DMT_AFE_BRIDGE_BASE	0x1400	/* HwAfeA60928{Read,Write}(0x10, idx) */
#define ECNT_DMT_AFE_BRIDGE_STRIDE	0x10	/* her slot 16 bayt aralikli */
#define ECNT_DMT_AFE_BRIDGE_SLOTS	16

/* DMT Diag blogu (0x1f900000) */
#define ECNT_DMT_DIAG_DPSK_CTRL		0x0c03	/* u8: HwDiagDpsk */
#define ECNT_DMT_DIAG_INT_PERIOD	0x0c0b	/* u8: HwDiagSetIntPeriod */
#define ECNT_DMT_DIAG_SIG_DETECT	0x0c18	/* u8/u32: HwDiagGetSigDetectData */
#define ECNT_DMT_DIAG_ST_INDICATION	0x0c19	/* u8: HwDiagGetSTindication */
#define ECNT_DMT_DIAG_SEG_SYNC_SYM	0x0c1a	/* u8: HwDiagGetSegSynchroSymbNum */
#define ECNT_DMT_DIAG_DPSK_DATA		0x0c1b	/* u8: HwDiagReadDpsk (G.994.1 RX bit!) */
#define ECNT_DMT_DIAG_FFT_OVF		0x0c1c	/* u32: HwDiagGet_FFT_IFFT_Overflow */
#define ECNT_DMT_DIAG_RVB_SYNC32	0x0c30	/* u32: HwDiagGetRvbSynchroDetData32 */
#define ECNT_DMT_DIAG_RX_SYM_CNT	0x0c34	/* [8:0] symbol, [23:16] superframe */
#define ECNT_DMT_DIAG_SYM_MASK		0x1ffU
#define ECNT_DMT_DIAG_SF_SHIFT		16
#define ECNT_DMT_DIAG_SF_MASK		0xffU
#define ECNT_DMT_DIAG_MODE		0x0c39	/* u8 [3:0]: HwDiagSetDiagMode */
#define ECNT_DMT_DIAG_RAM_ADDR		0x0c3a	/* u16 (0..2917): HwDiagReadDiagRam */
#define ECNT_DMT_DIAG_RAM_DATA		0x0c3c	/* u32: HwDiagReadDiagRam */
#define ECNT_DMT_DIAG_RAM_MAX_IDX	2917U
#define ECNT_DMT_DIAG_B43_TONE1		0x0c48	/* u16: HwDiagB43ToneIndexCfg (arg1) */
#define ECNT_DMT_DIAG_B43_TONE0		0x0c4a	/* u16: HwDiagB43ToneIndexCfg (arg0) */
#define ECNT_DMT_DIAG_B43_TONE2		0x0c4e	/* u16: HwDiagB43ToneIndexCfg (arg2) */

/* DMT SymGen blogu (0x1f900000) - G.994.1 TX DPSK / FIFO */
#define ECNT_DMT_SYMGEN_DPSK_CTRL	0x0500	/* u32: HwSymGenDpskSym / ToneReq */
#define ECNT_DMT_SYMGEN_CMD_TONE_REQ	0x40801149U	/* HwSymGenToneReq() (mode=0) */
#define ECNT_DMT_SYMGEN_CMD_TONE_REQ_M1	0x41801149U	/* HwSymGenToneReq() (mode=1) */
#define ECNT_DMT_TXFLTR_GAIN_W		0x0888	/* u32: HwTxFltrSetGain */
#define ECNT_DMT_TXFLTR_GAIN_RTONES	0x000f11b2U	/* GhsRTonesReq() kazanci */
#define ECNT_DMT_SYS_INT_MASK_W		0x000c	/* BE: +0f=0 (tekil G.hs/sembol kesme) */
#define ECNT_DMT_SYS_INT_MASK_SINGLE	0x00010100U	/* showtime_live_snap birebir */
#define ECNT_DMT_QAM_RMS_4QAM_PWR	0x0420	/* u32: HwQamSetRms4QamPwr */
#define ECNT_DMT_QAM_RMS_4QAM_VAL	0x0016a09eU	/* GhsDmtReset() birebir */
#define ECNT_DMT_SYMGEN_STATE_FREE	0x0507	/* u8: HwSymGenGetFreeStateSize */
#define ECNT_DMT_SYMGEN_FIFO_CLR	0x050f	/* u8: 1 = state FIFO temizle */
#define ECNT_DMT_SYMGEN_FIFO_DATA	0x0513	/* u8: TX veri FIFO portu */
#define ECNT_DMT_SYMGEN_DATA_FLUSH	0x0517	/* u8: 1 = HwSymGenFlushInitFifo (veri FIFO) */
#define ECNT_DMT_SYMGEN_FIFO_FREE	0x051a	/* u16: veri FIFO bos alan (bayt) */

/* DMT Feq Watch-Tone blogu (0x1f900000) */
#define ECNT_DMT_FEQ_WT_EN(n)		(0x0a3dU + ((n) * 4U))
#define ECNT_DMT_FEQ_WT_TONE(n)		(0x0a3eU + ((n) * 4U))

/* DMT RxTPSTC blogu (0x1f900000) */
#define ECNT_DMT_RXTPSTC_MODE		0x1080	/* [1:0] mode, [31:30] mode_slt */
#define ECNT_DMT_RXTPSTC_STATE		0x1088	/* ptm0 [7:6], ptm1 [23:22], atm0 [3:0], atm1 [19:16] */
#define ECNT_DMT_RXTPSTC_ATM_ALL	0x1094
#define ECNT_DMT_RXTPSTC_ATM_USR	0x1098
#define ECNT_DMT_RXTPSTC_ATM_HEC	0x109c
#define ECNT_DMT_RXTPSTC_ATM_IDLE	0x10a0
#define ECNT_DMT_RXTPSTC_ATM_ERR_USR	0x10a4
#define ECNT_DMT_RXTPSTC_ATM_PTI	0x10a8

/* DMT TxTPSTC blogu (0x1f900000) */
#define ECNT_DMT_TXTPSTC_CTRL		0x0f00	/* HwTxTPSTCSetMode / bitrev */
#define ECNT_DMT_TXTPSTC_PTM_NORM_CNT	0x0f24	/* HwTxTPSTCGetPtmNormalCnt */
#define ECNT_DMT_TXTPSTC_PTM_ERR_CNT	0x0f28	/* HwTxTPSTCGetPtmErrorCnt */
#define ECNT_DMT_TXTPSTC_ATM_CELL	0x0f2c	/* HwTxTPSTCSetAtmCell */

/* DMT BAND blogu (0x1f900000) - Canli VDSL2 17a Showtime olcumu */
#define ECNT_DMT_BAND_US1		0x0e00	/* 0x04b50367: [871..1205] */
#define ECNT_DMT_BAND_US2		0x0e04	/* 0x0ade07b4: [1972..2782] */
#define ECNT_DMT_BAND_17A_US1_VAL	0x04b50367U
#define ECNT_DMT_BAND_17A_US2_VAL	0x0ade07b4U

/* DMT SYS Showtime zamanlama / ton sayaci sabitleri (0x1f900000) */
#define ECNT_DMT_SYS_TONE_COUNTS	0x001c	/* [31:16] RX ton, [15:0] TX ton */
#define ECNT_DMT_SYS_CP_CE_0		0x0024	/* canli 17a: 0x008000e0 */
#define ECNT_DMT_SYS_CP_CE_1		0x0028	/* canli 17a: 0x02200140 */
#define ECNT_DMT_SYS_CP_CE_2		0x002c	/* canli 17a: 0x02800100 */

/* DMT FEQ blogu (0x1f900000) */
#define ECNT_DMT_FEQ_CTRL_W		0x0a00	/* +01 auto_trn_pat, +02 cyc_trn, +03 bypass */
#define ECNT_DMT_FEQ_TRAIN_PAT		0x0a08	/* BE +0x0a0b: train_pat_type */
#define ECNT_DMT_FEQ_OP_MODES		0x0a0c	/* BE +0c..+0f: st_d, st_p, it_d, it_p */
#define ECNT_DMT_FEQ_PILOT_CFG_W	0x0a28	/* +29 pilot_num, +2a bypass_sync, +2b filt */
#define ECNT_DMT_FEQ_PILOT1_IDX		0x0a2c	/* canli 17a pilot tonu: 502 (0x1f6) */
#define ECNT_DMT_FEQ_STEP_UTHR_W	0x0a34	/* +35/+36 step_size, +37 u_thresh */
#define ECNT_DMT_FEQ_17A_PILOT_VAL	502U

/* DMT RXFLTR / AGC blogu (0x1f900000) - M7.4 veri yolu teshisi */
#define ECNT_DMT_AGC_BASE_W		0x07c0
#define ECNT_DMT_AGC_CLIP_W		0x07c4	/* HwAgcGetClipCounter */
#define ECNT_DMT_AGC_RX_PWR		0x07c8	/* HwAgcGetRxPwr (u32) */
#define ECNT_DMT_RXFLTR_CTRL_W		0x08c0	/* +08c3 HwRxFltrSyncClrBit */
#define ECNT_DMT_RXFLTR_GAIN_W		0x08c4	/* +08c6 u16 HwRxFltrGetGain */
#define ECNT_DMT_RXFLTR_CLIP_CNT	0x08d4	/* HwRxFltrGetClipCounter */
#define ECNT_DMT_RXFLTR_OVFL_CNT	0x08d8	/* HwRxFltrGetOvflCounter */
#define ECNT_DMT_TEQ_DVGA_GAIN_W	0x092c	/* +092c u16 HwTeqGetUpDvgaGain */

/* DMT TEQ blogu (0x1f900000) */
#define ECNT_DMT_TEQ_RATIO_CHDLY	0x0904	/* BE +04 ratio, +06..07 chdly_off */
#define ECNT_DMT_TEQ_PEAK_TAP_W		0x0920	/* BE +0922: b_peak_tap */
#define ECNT_DMT_TEQ_REAL_CHDLY_IDX	0x0944	/* HwTeqGetRealChdlyIndex */
#define ECNT_DMT_TEQ_CHDLY_FSM_W	0x0948	/* BE +094a: chdly_fsm_state */
#define ECNT_DMT_TEQ_OUT_MAX_VAL	0x0958	/* HwTeqGetOutputMaxValue */

/* Yardimci GDMA blogu (0x1fb30000) */
#define ECNT_GDMA_DONE_INT		0x0204	/* HwGdmaGetDoneint */
#define ECNT_GDMA_FIN_STS		0x02a8	/* HwGdmaGetFinSts */

#endif /* _ECONET_DMT_REGS_H_ */
