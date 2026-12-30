// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_hal.c - EcoNet EN751221 DMT/AFE donanim soyutlama katmani (HAL)
 *
 * Prensip: Pasif okuma (ioread32) ile donanim durumunu degistiren islemler
 * (reset, seri AFE komut tetikleme) kesin olarak ayrilmistir.
 */

#include <linux/kernel.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/errno.h>

#include "dmt_regs.h"
#include "econet_dmt_hal.h"

int ecnt_hal_map(struct ecnt_dmt_hw *hw, bool allow_hw_write)
{
	if (!hw)
		return -EINVAL;

	hw->allow_hw_write = allow_hw_write;
	hw->dmt_base = ioremap(ECNT_DMT_PHYS_BASE, ECNT_DMT_PHYS_SIZE);
	hw->scu_base = ioremap(ECNT_SCU_PHYS_BASE, ECNT_SCU_PHYS_SIZE);
	hw->pll_base = ioremap(ECNT_PLL_PHYS_BASE, ECNT_PLL_PHYS_SIZE);
	hw->chip_base = ioremap(ECNT_CHIP_INFO_PHYS_BASE, ECNT_CHIP_INFO_PHYS_SIZE);

	if (!hw->dmt_base || !hw->scu_base || !hw->pll_base || !hw->chip_base) {
		ecnt_hal_unmap(hw);
		return -ENOMEM;
	}
	return 0;
}

void ecnt_hal_unmap(struct ecnt_dmt_hw *hw)
{
	if (!hw)
		return;
	if (hw->dmt_base) {
		iounmap(hw->dmt_base);
		hw->dmt_base = NULL;
	}
	if (hw->scu_base) {
		iounmap(hw->scu_base);
		hw->scu_base = NULL;
	}
	if (hw->pll_base) {
		iounmap(hw->pll_base);
		hw->pll_base = NULL;
	}
	if (hw->chip_base) {
		iounmap(hw->chip_base);
		hw->chip_base = NULL;
	}
}

void ecnt_hal_read_snapshot(const struct ecnt_dmt_hw *hw,
			    struct ecnt_dmt_snapshot *s)
{
	if (!hw || !s)
		return;

	s->scu_rst_ctrl1 = ioread32(hw->scu_base + ECNT_SCU_RST_CTRL1);
	s->scu_dmt_bank  = ioread32(hw->scu_base + ECNT_SCU_DMT_BANK);
	s->scu_strap_xtl = ioread32(hw->scu_base + ECNT_SCU_STRAP_XTL);
	s->scu_afe_ctrl  = ioread32(hw->scu_base + ECNT_SCU_AFE_CTRL);

	s->pll_ulj_ctrl  = ioread32(hw->pll_base + ECNT_PLL_ULJ_CTRL);
	s->pll_fnpll_sts = ioread32(hw->pll_base + ECNT_PLL_FNPLL_STATUS);

	s->chip_214      = ioread32(hw->chip_base + ECNT_CHIP_INFO_REG_214);
	s->chip_218      = ioread32(hw->chip_base + ECNT_CHIP_INFO_REG_218);

	s->afe_cmd_sts      = ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_STATUS);
	s->afe_cmd_rdata    = ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_RDATA);
	s->afe_cmd_dir_page = ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_DIR_PAGE);

	s->sys_version   = ioread32(hw->dmt_base + ECNT_DMT_SYS_VERSION);
	s->sys_int_sts   = ioread32(hw->dmt_base + ECNT_DMT_SYS_INT_STATUS);
	s->sys_mode      = ioread32(hw->dmt_base + ECNT_DMT_SYS_MODE);
	s->sys_fft       = ioread32(hw->dmt_base + ECNT_DMT_SYS_FFT);
	s->sys_abist     = ioread32(hw->dmt_base + ECNT_DMT_SYS_ABIST_STATUS);

	s->diag_rx_sym   = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RX_SYM_CNT);

	s->rxtpstc_mode  = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_MODE);
	s->rxtpstc_state = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_STATE);
	s->atm_all       = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_ATM_ALL);
	s->atm_usr       = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_ATM_USR);
	s->atm_hec       = ioread32(hw->dmt_base + ECNT_DMT_RXTPSTC_ATM_HEC);
}

/* HwAfeA60928Read(0x10, idx) karsiligi: dahili AFE kopru penceresi (pasif) */
u32 ecnt_hal_read_afe_bridge(const struct ecnt_dmt_hw *hw, u8 idx)
{
	u32 off = ECNT_DMT_AFE_BRIDGE_BASE + ((u32)idx * ECNT_DMT_AFE_BRIDGE_STRIDE);

	return ioread32(hw->dmt_base + off);
}

/* HwNpDmtReset() karsiligi: yalnizca allow_hw_write=1 ise calisir (M2) */
int ecnt_hal_dmt_soft_reset(struct ecnt_dmt_hw *hw)
{
	u32 v;

	if (!hw || !hw->scu_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	v = ioread32(hw->scu_base + ECNT_SCU_DMT_BANK);
	iowrite32(v | ECNT_SCU_DMT_BANK_RST, hw->scu_base + ECNT_SCU_DMT_BANK);
	mdelay(1);
	v = ioread32(hw->scu_base + ECNT_SCU_DMT_BANK);
	iowrite32(v & ~ECNT_SCU_DMT_BANK_RST, hw->scu_base + ECNT_SCU_DMT_BANK);
	return 0;
}

/*
 * HwAfeA60928Read(0x5d, afe_addr) komut tetikleme karsiligi (M2).
 * DIKKAT: Harici AFE okuma islemi register yazmasi gerektirdiginden
 * allow_hw_write=0 iken kesinlikle engellenir.
 */
int ecnt_hal_afe_ext_trigger_read(struct ecnt_dmt_hw *hw, u32 afe_addr)
{
	int i;

	if (!hw || !hw->dmt_base || !hw->scu_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	/* Not: EN751221'de 0x1fb00860 = 0xdeadbeef dondugunden dokunulmaz */
	iowrite8(ECNT_DMT_AFE_PAGE_EXT_SER, hw->dmt_base + ECNT_DMT_AFE_CMD_PAGE);
	iowrite8(0x00, hw->dmt_base + ECNT_DMT_AFE_CMD_DIR);
	iowrite32(afe_addr, hw->dmt_base + ECNT_DMT_AFE_CMD_ADDR);
	iowrite8(0x01, hw->dmt_base + ECNT_DMT_AFE_CMD_TRIG);

	for (i = 0; i < 4000; i++) {
		udelay(250);
		if (ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_STATUS) &
		    ECNT_DMT_AFE_CMD_RD_DONE)
			return 0;
	}
	return -ETIMEDOUT;
}

int ecnt_hal_afe_ext_read(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 *out_val)
{
	int ret;

	if (!out_val)
		return -EINVAL;
	ret = ecnt_hal_afe_ext_trigger_read(hw, afe_addr);
	if (ret)
		return ret;
	*out_val = ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_RDATA);
	/* Stok HwAfeA60928Read cikisinda sayfa 0x10 (dahili) moduna doner */
	iowrite8(ECNT_DMT_AFE_PAGE_INTERNAL, hw->dmt_base + ECNT_DMT_AFE_CMD_PAGE);
	iowrite8(ECNT_DMT_AFE_PAGE_EXT_SER, hw->dmt_base + ECNT_DMT_AFE_CMD_DIR);
	return 0;
}

/* HwSymGenGetFreeDataSize() karsiligi (pasif okuma) */
u16 ecnt_hal_symgen_free_size(const struct ecnt_dmt_hw *hw)
{
	return ioread16(hw->dmt_base + ECNT_DMT_SYMGEN_FIFO_FREE);
}

/* HwSymGenGetFreeStateSize() karsiligi (pasif okuma) */
u8 ecnt_hal_symgen_free_state_size(const struct ecnt_dmt_hw *hw)
{
	return ioread8(hw->dmt_base + ECNT_DMT_SYMGEN_STATE_FREE);
}

/* HwSymGenClrFifo() karsiligi: state FIFO temizler (M2/M3 yazma korumali) */
int ecnt_hal_symgen_clr_fifo(struct ecnt_dmt_hw *hw)
{
	int i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1, hw->dmt_base + ECNT_DMT_SYMGEN_FIFO_CLR);
	/* 0x050f bir sonraki DMT sembolunde (~250us) kendini sifirlar; beklemeden 0x0500 yazilirsa komut silinir */
	for (i = 0; i < 20; i++) {
		udelay(250);
		if ((ioread8(hw->dmt_base + ECNT_DMT_SYMGEN_FIFO_CLR) & 1U) == 0U)
			break;
	}
	return 0;
}

/* HwSymGenFlushInitFifo() karsiligi: TX veri FIFO temizler (M2/M3 yazma korumali) */
int ecnt_hal_symgen_flush_data_fifo(struct ecnt_dmt_hw *hw)
{
	int i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(1, hw->dmt_base + ECNT_DMT_SYMGEN_DATA_FLUSH);
	for (i = 0; i < 12; i++) {
		udelay(250);
		if ((ioread8(hw->dmt_base + ECNT_DMT_SYMGEN_DATA_FLUSH) & 1U) == 0U)
			break;
	}
	return 0;
}

/* HwSymGenInsertData() karsiligi (M2/M3 yazma korumali) */
int ecnt_hal_symgen_write_fifo(struct ecnt_dmt_hw *hw, const u8 *buf, u16 len)
{
	u16 i;

	if (!hw || !hw->dmt_base || !buf)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;
	if (ecnt_hal_symgen_free_size(hw) < len)
		return -ENOSPC;

	for (i = 0; i < len; i++)
		iowrite8(buf[i], hw->dmt_base + ECNT_DMT_SYMGEN_FIFO_DATA);
	return 0;
}

/* HwDiagB43ToneIndexCfg() karsiligi (M2/M3 yazma korumali) */
int ecnt_hal_diag_set_b43_tones(struct ecnt_dmt_hw *hw, u16 t0, u16 t1, u16 t2)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite16(t0, hw->dmt_base + ECNT_DMT_DIAG_B43_TONE0);
	iowrite16(t1, hw->dmt_base + ECNT_DMT_DIAG_B43_TONE1);
	iowrite16(t2, hw->dmt_base + ECNT_DMT_DIAG_B43_TONE2);
	return 0;
}

/* HwDiagReadDiagRam() karsiligi (adres yazma gerektirdiginden M2 korumali) */
int ecnt_hal_diag_read_ram(struct ecnt_dmt_hw *hw, u16 idx, u32 *out_val)
{
	if (!hw || !hw->dmt_base || !out_val)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;
	if (idx > ECNT_DMT_DIAG_RAM_MAX_IDX)
		idx = ECNT_DMT_DIAG_RAM_MAX_IDX;

	iowrite16(idx, hw->dmt_base + ECNT_DMT_DIAG_RAM_ADDR);
	udelay(60);
	*out_val = ioread32(hw->dmt_base + ECNT_DMT_DIAG_RAM_DATA);
	return 0;
}

/* HwSysSetDmtIntMask(0, enable): donanim active-low (0=unmask/acik, 1=mask/kapali) */
int ecnt_hal_set_int_mask_all(struct ecnt_dmt_hw *hw, bool enable)
{
	u8 v = enable ? 0 : 1;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_INT_MASK_A);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_INT_MASK_B);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_INT_MASK_C);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_INT_MASK_D);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_INT_MASK_E);
	return 0;
}

/* HwSysSetClrIsr() + HwSysWcIsr() karsiligi */
int ecnt_hal_clear_isr(struct ecnt_dmt_hw *hw, u8 mask)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(mask, hw->dmt_base + ECNT_DMT_SYS_INT_CLR);
	iowrite8(1, hw->dmt_base + ECNT_DMT_SYS_INT_WC);
	return 0;
}

/* HwSysLoopback() karsiligi: DMT ici dijital loopback */
int ecnt_hal_set_loopback(struct ecnt_dmt_hw *hw, bool enable)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(enable ? 1 : 0, hw->dmt_base + ECNT_DMT_SYS_LOOPBACK);
	return 0;
}

/* HwSysSetAbistMode + HwSysSetAbistTxDmtEn karsiligi */
/* HwAfeA60928SetDigitalLoopBack(sw=168 -> slot[0x17] bit 16) + HwSysLoopback */
int ecnt_hal_set_digital_loopback(struct ecnt_dmt_hw *hw, u8 sys_lpbk, bool afe_dig_lpbk)
{
	u32 v;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	v = ioread32(hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + (0x17U * ECNT_DMT_AFE_BRIDGE_STRIDE));
	if (afe_dig_lpbk)
		v |= BIT(16);
	else
		v &= ~BIT(16);
	iowrite32(v, hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + (0x17U * ECNT_DMT_AFE_BRIDGE_STRIDE));
	iowrite8(sys_lpbk, hw->dmt_base + ECNT_DMT_SYS_LOOPBACK);
	return 0;
}

int ecnt_hal_abist_enable(struct ecnt_dmt_hw *hw, bool enable)
{
	u8 v = enable ? 1 : 0;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_ABIST_MODE_A);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_ABIST_MODE_B);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_ABIST_MODE_C);
	iowrite8(v, hw->dmt_base + ECNT_DMT_SYS_ABIST_TX_EN);
	return 0;
}

/* HwSysGetAbistStatus + ham HwSysGetAbistRpt sayaclari (pasif) */
void ecnt_hal_abist_read_report(const struct ecnt_dmt_hw *hw,
				struct ecnt_abist_report *out)
{
	if (!hw || !hw->dmt_base || !out)
		return;

	out->status = ioread8(hw->dmt_base + ECNT_DMT_SYS_ABIST_STS_B);
	out->rpt0 = ioread32(hw->dmt_base + ECNT_DMT_SYS_ABIST_RPT_0);
	out->rpt1 = ioread32(hw->dmt_base + ECNT_DMT_SYS_ABIST_RPT_1);
	out->rpt2 = ioread32(hw->dmt_base + ECNT_DMT_SYS_ABIST_RPT_2);
}
