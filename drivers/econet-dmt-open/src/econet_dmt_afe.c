// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_afe.c - EcoNet EN751221 AFE (A60928 / EN7556) surucu katmani
 *
 * Not: M1 ve M2 canli donanim olcumlerine gore EN751221 uzerinde:
 *   - 0x1fb00860 (eski AFE_CTRL) 0xdeadbeef dondugu icin KULLANILMAZ.
 *   - Harici seri erisim DMT_BASE + 0x0812..0x0843 (page=0x5d) uzerinden calisir.
 *   - Dahili kopru DMT_BASE + 0x1400 + (slot * 0x10) (page=0x10) uzerindedir.
 */

#include <linux/kernel.h>
#include <linux/io.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/delay.h>

#include "dmt_regs.h"
#include "econet_dmt_afe.h"

/* M1 (aktif VDSL2 durumu) ve M2 (soft_reset sonrasi) farkindan cikarilan slotlar */
struct ecnt_afe_slot_init {
	u8 idx;
	u32 val;
};

static const struct ecnt_afe_slot_init ecnt_vdsl_bridge_slots[] = {
	{ 0, 0x00060c48U },
	{ 1, 0x01941240U },
	{ 2, 0x00550133U },
	{ 4, 0x00000601U },
	{ 5, 0x01a11107U },
	{ 6, 0x04000000U },
	{ 7, 0x40000000U },
};

/*
 * M7.2: Ana modem canli VDSL2 17a Showtime fotografından (showtime_live_snap.txt)
 * alinan tam dahili AFE kopru profili (slot[0..14]).
 */
static const struct ecnt_afe_slot_init ecnt_vdsl_full_bridge_slots[] = {
	{  0, 0x00060cf8U },
	{  1, 0x01941240U },
	{  2, 0x00550133U },
	{  3, 0x08cfc1b7U },
	{  4, 0x00000601U },
	{  5, 0x01f11007U },
	{  6, 0x00000000U },
	{  7, 0x70000000U },
	{  8, 0x3fff7cd2U },
	{  9, 0x01000f00U },
	{ 10, 0x04021043U },
	{ 11, 0x00010632U },
	{ 12, 0x000080bcU },
	{ 13, 0x00018000U },
	{ 14, 0x00500050U },
};

/*
 * M7.0: en7556_register_map + HwAfeA60928SetDslMode / OtherParam analizi ile
 * dogrulanan page=0x5d (EN7556) VDSL2 read-modify-write tablosu.
 */
struct ecnt_afe_rmw_entry {
	u8 addr;
	u8 mask;
	u8 val;
};

static const struct ecnt_afe_rmw_entry ecnt_en7556_vdsl_rmw[] = {
	{ 0x00, 0x80, 0x80 }, /* sw=52  bit[7]   = 1 (M2.5 canli: 0x80) */
	{ 0x02, 0x3c, 0x0c }, /* sw=65  bit[5:2] = 3 (M2.5 canli: 0x0d) */
	{ 0x03, 0x1f, 0x00 }, /* sw=68/69 bit[4:0] = 0 */
	{ 0x04, 0x40, 0x40 }, /* sw=71  bit[6]   = 1 (M2.5 canli: 0x40) */
	{ 0x05, 0xfc, 0x00 }, /* sw=76/77 bit[7:2] = 0 */
	{ 0x06, 0xff, 0x2f }, /* sw=79/80 [7:4]=2, [3:0]=0xf */
	{ 0x07, 0xf8, 0x00 }, /* sw=81/82 bit[7:3] = 0 */
	{ 0x08, 0xf8, 0x00 }, /* sw=84/85 bit[7:3] = 0 */
	{ 0x09, 0xcf, 0x80 }, /* sw=87/89 [7:6]=2, [3:0]=0 */
	{ 0x0a, 0x01, 0x01 }, /* sw=95  bit[0]   = 1 */
	{ 0x10, 0x80, 0x00 }, /* sw=109 bit[7]   = 0 */
	{ 0x11, 0x01, 0x01 }, /* sw=117 bit[0]   = 1 */
	{ 0x16, 0x04, 0x04 }, /* sw=131 bit[2]   = 1 */
	{ 0x1f, 0xff, 0xff }, /* sw=147 bit[7:0] = 0xff */
};

int ecnt_afe_detect(struct ecnt_dmt_hw *hw, struct ecnt_afe_info *info)
{
	int rc;

	if (!hw || !info)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	memset(info, 0, sizeof(*info));
	info->chip_214 = ioread32(hw->chip_base + ECNT_CHIP_INFO_REG_214);
	info->chip_218 = ioread32(hw->chip_base + ECNT_CHIP_INFO_REG_218);

	rc = ecnt_hal_afe_ext_read(hw, 0x2e, &info->reg_2e);
	if (rc)
		return rc;
	rc = ecnt_hal_afe_ext_read(hw, 0x00, &info->reg_00);
	if (rc)
		return rc;
	rc = ecnt_hal_afe_ext_read(hw, 0x02, &info->reg_02);
	if (rc)
		return rc;
	rc = ecnt_hal_afe_ext_read(hw, 0x04, &info->reg_04);
	if (rc)
		return rc;

	/* Stok HwAfeA60928HwInit ilk olarak 0x5d/0x2e okuyup EN7556 reg'ine yazar */
	info->en7556_hint = (info->reg_2e != 0 && info->reg_2e != 0xff);
	return 0;
}

/*
 * HwAfeA60928WriteMulti(slot=0) + HwAfeA60928WriteMultiEnable(0x5d, 1)
 * Not: EN751221'de 0x1fb00860 = 0xdeadbeef oldugundan dokunulmaz.
 */
int ecnt_afe_ext_write(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 val)
{
	int i;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(afe_addr, hw->dmt_base + ECNT_DMT_AFE_CMD_ADDR);
	iowrite32(val, hw->dmt_base + ECNT_DMT_AFE_CMD_WDATA0);
	iowrite8(ECNT_DMT_AFE_PAGE_EXT_SER, hw->dmt_base + ECNT_DMT_AFE_CMD_PAGE);
	/* Stok HwAfeA60928WriteMultiEnable+0x218: page=0x5d icin 0x0842=0x00 */
	iowrite8(0x00, hw->dmt_base + ECNT_DMT_AFE_CMD_DIR);
	iowrite8(0x00, hw->dmt_base + ECNT_DMT_AFE_CMD_CNT);   /* count - 1 = 0 */
	iowrite8(0x00, hw->dmt_base + ECNT_DMT_AFE_CMD_TRIG);  /* multi-write trig */

	for (i = 0; i < 4000; i++) {
		udelay(250);
		if (ioread32(hw->dmt_base + ECNT_DMT_AFE_CMD_STATUS) &
		    ECNT_DMT_AFE_CMD_WR_DONE) {
			iowrite8(ECNT_DMT_AFE_PAGE_INTERNAL,
				 hw->dmt_base + ECNT_DMT_AFE_CMD_PAGE);
			return 0;
		}
	}
	return -ETIMEDOUT;
}

int ecnt_afe_ext_rmw(struct ecnt_dmt_hw *hw, u32 afe_addr, u32 mask, u32 val)
{
	u32 cur = 0, next;
	int rc;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	if ((mask & 0xffU) == 0xffU)
		return ecnt_afe_ext_write(hw, afe_addr, val & 0xffU);

	rc = ecnt_hal_afe_ext_read(hw, afe_addr, &cur);
	if (rc)
		return rc;
	next = (cur & ~(mask & 0xffU)) | (val & mask & 0xffU);
	if (next == (cur & 0xffU))
		return 0;
	return ecnt_afe_ext_write(hw, afe_addr, next);
}

int ecnt_afe_init_en7556_vdsl(struct ecnt_dmt_hw *hw,
			      struct ecnt_afe_en7556_report *rpt)
{
	struct ecnt_afe_en7556_report local;
	size_t i;
	int rc;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	memset(&local, 0, sizeof(local));
	/* HwAfeA60928HwInit: once 0x2e oku (EN7556 varlik/ayar kontrolu) */
	rc = ecnt_hal_afe_ext_read(hw, 0x2e, &local.reg_2e);
	if (rc)
		return rc;

	for (i = 0; i < ARRAY_SIZE(ecnt_en7556_vdsl_rmw); i++) {
		const struct ecnt_afe_rmw_entry *e = &ecnt_en7556_vdsl_rmw[i];

		rc = ecnt_afe_ext_rmw(hw, e->addr, e->mask, e->val);
		if (rc)
			local.errors++;
		else
			local.applied++;
	}

	/* Geri okuma dogrulamasi */
	ecnt_hal_afe_ext_read(hw, 0x00, &local.readback_00);
	ecnt_hal_afe_ext_read(hw, 0x02, &local.readback_02);
	ecnt_hal_afe_ext_read(hw, 0x04, &local.readback_04);
	ecnt_hal_afe_ext_read(hw, 0x06, &local.readback_06);
	ecnt_hal_afe_ext_read(hw, 0x09, &local.readback_09);
	ecnt_hal_afe_ext_read(hw, 0x11, &local.readback_11);
	ecnt_hal_afe_ext_read(hw, 0x16, &local.readback_16);
	ecnt_hal_afe_ext_read(hw, 0x1f, &local.readback_1f);

	if (rpt)
		*rpt = local;
	return local.errors ? -EIO : 0;
}

/*
 * M16.1 canli stok Showtime (rmmod hemen sonrasi, soft_reset oncesi) yakalamasindan
 * alinan tam EN7556 (page=0x5d) analog/TX/RX profili.
 * Onceki 14-RMW profilinde eksik olan 0x01, 0x0a, 0x0c..0x0f, 0x12..0x15, 0x17, 0x19, 0x1a dahil!
 */
static const struct ecnt_afe_rmw_entry ecnt_en7556_showtime_full[] = {
	{ 0x00, 0xff, 0x80 },
	{ 0x01, 0xff, 0x15 }, /* sw=61/62/63 - onceki tabloda YOKTU */
	{ 0x02, 0xff, 0x09 },
	{ 0x03, 0xff, 0x00 },
	{ 0x04, 0xff, 0x00 }, /* canli stok: 0x00 (eski RMW 0x40 yaziyordu) */
	{ 0x05, 0xff, 0x00 },
	{ 0x06, 0xff, 0x2f },
	{ 0x07, 0xff, 0x00 },
	{ 0x08, 0xff, 0x00 },
	{ 0x09, 0xff, 0x80 },
	{ 0x0a, 0xff, 0xf9 }, /* sw=90..95 */
	{ 0x0c, 0xff, 0x80 },
	{ 0x0d, 0xff, 0x02 },
	{ 0x0e, 0xff, 0x02 },
	{ 0x0f, 0xff, 0x1a },
	{ 0x10, 0xff, 0x60 },
	{ 0x11, 0xff, 0x10 },
	{ 0x12, 0xff, 0xe2 }, /* sw=122 */
	{ 0x13, 0xff, 0x80 }, /* sw=124 */
	{ 0x14, 0xff, 0x10 }, /* sw=126 */
	{ 0x15, 0xff, 0x33 }, /* sw=128/129 */
	{ 0x16, 0xff, 0x04 }, /* sw=131/132 */
	{ 0x17, 0xff, 0x22 },
	{ 0x19, 0xff, 0xa0 }, /* HwAfeA60928SetDslMode sw=141 */
	{ 0x1a, 0xff, 0xec }, /* HwAfeA60928SetDslMode sw=142 */
	{ 0x1f, 0xff, 0xff }, /* sw=147 */
};

int ecnt_afe_init_en7556_full_showtime(struct ecnt_dmt_hw *hw, u32 *ok_cnt, u32 *err_cnt)
{
	size_t i;
	u32 ok = 0, err = 0;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	for (i = 0; i < ARRAY_SIZE(ecnt_en7556_showtime_full); i++) {
		const struct ecnt_afe_rmw_entry *e = &ecnt_en7556_showtime_full[i];

		if (ecnt_afe_ext_write(hw, e->addr, e->val) == 0)
			ok++;
		else
			err++;
	}
	if (ok_cnt)
		*ok_cnt = ok;
	if (err_cnt)
		*err_cnt = err;
	return err ? -EIO : 0;
}

int ecnt_afe_write_bridge_slot(struct ecnt_dmt_hw *hw, u8 idx, u32 val)
{
	u32 off;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;
	if (idx >= ECNT_DMT_AFE_BRIDGE_SLOTS)
		return -EINVAL;

	off = ECNT_DMT_AFE_BRIDGE_BASE + ((u32)idx * ECNT_DMT_AFE_BRIDGE_STRIDE);
	iowrite32(val, hw->dmt_base + off);
	return 0;
}

static int ecnt_afe_apply_slot_table(struct ecnt_dmt_hw *hw,
				     const struct ecnt_afe_slot_init *tbl,
				     size_t count, u8 *mismatches)
{
	size_t i;
	u8 diff = 0;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	for (i = 0; i < count; i++) {
		u8 idx = tbl[i].idx;
		u32 want = tbl[i].val;
		u32 got;

		ecnt_afe_write_bridge_slot(hw, idx, want);
		got = ecnt_hal_read_afe_bridge(hw, idx);
		if (got != want) {
			pr_info("econet_dmt_afe: slot[%u] want=0x%08x got=0x%08x\n",
				idx, want, got);
			diff++;
		}
	}

	if (mismatches)
		*mismatches = diff;
	return 0;
}

int ecnt_afe_apply_vdsl_bridge_defaults(struct ecnt_dmt_hw *hw, u8 *mismatches)
{
	return ecnt_afe_apply_slot_table(hw, ecnt_vdsl_bridge_slots,
					 ARRAY_SIZE(ecnt_vdsl_bridge_slots),
					 mismatches);
}

int ecnt_afe_apply_full_vdsl_bridge(struct ecnt_dmt_hw *hw, u8 *mismatches)
{
	return ecnt_afe_apply_slot_table(hw, ecnt_vdsl_full_bridge_slots,
					 ARRAY_SIZE(ecnt_vdsl_full_bridge_slots),
					 mismatches);
}

/* M3.2 Register Diff (reset vs aktif stok) ile dogrulanan AFE datapath/ADC FIFO */
int ecnt_afe_enable_datapath(struct ecnt_dmt_hw *hw)
{
	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	iowrite32(0x00000000U, hw->dmt_base + ECNT_DMT_AFE_SW_RST);
	iowrite32(0x1443070aU, hw->dmt_base + ECNT_DMT_AFE_CLK_CFG);
	iowrite32(0x00010054U, hw->dmt_base + ECNT_DMT_AFE_FIFO_CFG);
	iowrite32(0x00000101U, hw->dmt_base + ECNT_DMT_AFE_PATH_EN);
	iowrite32(0x00000001U, hw->dmt_base + ECNT_DMT_AFE_RUN);
	return 0;
}

/*
 * M23: tc3162_dmt.ko / m23_afe_sim.py ile EN751221 (0x1fbf8214=0x4841e005,
 * 0x1fbf8218=0x7c7cc000) uzerinde birebir dogrulanan stok G.994.1 VDSL2 (mode=6)
 * dahili kopru (page=0x10, slot 0x00..0x21) tablosu.
 * Showtime kalintisi icermez (0x1400=0x00060c48, 0x1470=0x00000000).
 * Not: slot 0x08 (0x1480) canli peak gostergesidir, yazilmaz.
 */
static const struct ecnt_afe_slot_init ecnt_en751221_ghs_p10_slots[] = {
	{ 0x00, 0x00060c48U },
	{ 0x01, 0x01941240U },
	{ 0x02, 0x00550133U },
	{ 0x03, 0x08cfc1b7U },
	{ 0x04, 0x00000601U },
	{ 0x05, 0x01f11007U }, /* TxWriteDACGain(11) (.bss+31704+9..13=0xff) */
	{ 0x06, 0x00000000U },
	{ 0x07, 0x00000000U },
	{ 0x09, 0x01000f00U },
	{ 0x0a, 0x04021043U },
	{ 0x0b, 0x00010632U },
	{ 0x0c, 0x000080bcU },
	{ 0x0d, 0x00018000U },
	{ 0x0e, 0x00500050U },
	{ 0x0f, 0x00000000U },
	{ 0x10, 0xffffffffU },
	{ 0x12, 0xffffffffU },
	{ 0x13, 0x00100021U },
	{ 0x14, 0x0ff51ac9U },
	{ 0x15, 0x1432617cU },
	{ 0x16, 0x00143011U },
	{ 0x17, 0x00000000U },
	{ 0x18, 0x00000001U },
	{ 0x1b, 0x04101308U },
	{ 0x1c, 0x00001800U },
	{ 0x1d, 0x00000003U },
	{ 0x1e, 0x00000406U },
	{ 0x1f, 0x04000000U },
	{ 0x20, 0x05400000U },
	{ 0x21, 0x00000000U },
};

/*
 * M23: EN7556 (page=0x5d) gercek stok G.994.1 VDSL2 (mode=6) + SetRxGain(1,0,1)
 * + MT7512SetDTTune tablosu (0x2e okunan deger geri yazilir, 0x01 ve 0x0d darbelenir).
 */
static const struct ecnt_afe_rmw_entry ecnt_en751221_ghs_p5d_table[] = {
	{ 0x00, 0xff, 0x80 },
	{ 0x01, 0xff, 0x05 }, /* HwAfeA60928SetDslMode(6): 0x05 -> 0x01 -> 0x00 */
	{ 0x01, 0xff, 0x01 },
	{ 0x01, 0xff, 0x00 },
	{ 0x02, 0xff, 0x0d },
	{ 0x03, 0xff, 0x00 },
	{ 0x04, 0xff, 0x40 },
	{ 0x05, 0xff, 0x02 },
	{ 0x06, 0xff, 0x5f }, /* SetRxGain(1,0,1) */
	{ 0x07, 0xff, 0x00 },
	{ 0x08, 0xff, 0x00 },
	{ 0x09, 0xff, 0x98 }, /* SetRxGain(1,0,1) */
	{ 0x0a, 0xff, 0x78 }, /* SetRxGain(1,0,1) */
	{ 0x0b, 0xff, 0x00 },
	{ 0x0c, 0xff, 0xb8 }, /* MT7512SetDTTune */
	{ 0x0d, 0xff, 0x00 }, /* MT7512SetDTTune: 0x00 -> 0x01 -> 0x00 */
	{ 0x0d, 0xff, 0x01 },
	{ 0x0d, 0xff, 0x00 },
	{ 0x0e, 0xff, 0x02 },
	{ 0x0f, 0xff, 0x00 },
	{ 0x10, 0xff, 0x60 },
	{ 0x11, 0xff, 0x10 },
	{ 0x12, 0xff, 0x62 },
	{ 0x13, 0xff, 0x00 },
	{ 0x14, 0xff, 0x10 },
	{ 0x15, 0xff, 0x33 },
	{ 0x16, 0xff, 0x04 },
	{ 0x17, 0xff, 0x22 },
	{ 0x18, 0xff, 0x00 },
	{ 0x19, 0xff, 0xa0 },
	{ 0x1a, 0xff, 0xec },
	{ 0x1b, 0xff, 0x00 },
	{ 0x1c, 0xff, 0x00 },
	{ 0x1d, 0xff, 0x00 },
	{ 0x1e, 0xff, 0x00 },
	{ 0x1f, 0xff, 0xff },
	{ 0x20, 0xff, 0x00 },
	{ 0x21, 0xff, 0x00 },
	{ 0x22, 0xff, 0x00 },
	{ 0x23, 0xff, 0x00 },
	{ 0x24, 0xff, 0x00 },
	{ 0x25, 0xff, 0x00 },
	{ 0x26, 0xff, 0x00 },
	{ 0x27, 0xff, 0x00 },
	{ 0x28, 0xff, 0x00 },
	{ 0x29, 0xff, 0x00 },
	{ 0x2a, 0xff, 0x00 },
	{ 0x2b, 0xff, 0x00 },
	{ 0x2c, 0xff, 0x00 },
	{ 0x2d, 0xff, 0x00 },
	{ 0x2f, 0xff, 0xff },
	{ 0x30, 0xff, 0x00 },
	{ 0x31, 0xff, 0x00 },
	{ 0x32, 0xff, 0x00 },
	{ 0x33, 0xff, 0x04 },
};

int ecnt_afe_init_en751221_vdsl_ghs(struct ecnt_dmt_hw *hw,
				    struct ecnt_afe_ghs_report *rpt)
{
	struct ecnt_afe_ghs_report local;
	size_t i;
	u32 reg_2e = 0;

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	memset(&local, 0, sizeof(local));

	/* 1. HwAfeA60928HwInit: 0x5d:0x2e degerini oku ve koru */
	if (ecnt_hal_afe_ext_read(hw, 0x2eU, &reg_2e) == 0)
		local.reg_2e = reg_2e & 0xffU;
	else
		local.reg_2e = 0x01U;

	/* 2. P10 (0x1400 + slot*0x10) tam stok G.994.1 VDSL2 kopru degerleri */
	for (i = 0; i < ARRAY_SIZE(ecnt_en751221_ghs_p10_slots); i++) {
		u8 idx = ecnt_en751221_ghs_p10_slots[i].idx;
		u32 want = ecnt_en751221_ghs_p10_slots[i].val;
		u32 off = ECNT_DMT_AFE_BRIDGE_BASE + ((u32)idx * ECNT_DMT_AFE_BRIDGE_STRIDE);

		iowrite32(want, hw->dmt_base + off);
		if (ioread32(hw->dmt_base + off) != want)
			local.p10_diff++;
	}

	/* 3. HwAfeA60928Cfg dijital AFE / FNPLL3 ayarlari (0x080c kullanilmaz) */
	iowrite32(0x90200042U, hw->dmt_base + 0x083c);
	iowrite8(0x0cU, hw->dmt_base + 0x0857);
	iowrite8(0x02U, hw->dmt_base + 0x0856);
	iowrite32(0x04021043U, hw->dmt_base + 0x0850); /* P10[0x0a] & 0x7fffffff */

	/* 4. EN7556 (page=0x5d) tam mode=6 + SetRxGain(1,0,1) + DTTune dizisi */
	for (i = 0; i < ARRAY_SIZE(ecnt_en751221_ghs_p5d_table); i++) {
		const struct ecnt_afe_rmw_entry *e = &ecnt_en751221_ghs_p5d_table[i];

		if (ecnt_afe_ext_write(hw, e->addr, e->val) == 0)
			local.p5d_ok++;
		else
			local.p5d_err++;
		if (e->addr == 0x0dU && e->val == 0x01U)
			udelay(250);
	}
	if (ecnt_afe_ext_write(hw, 0x2eU, local.reg_2e) == 0)
		local.p5d_ok++;
	else
		local.p5d_err++;

	/* 5. HwAfeA60928SetDslMode(6) + HwAfeSetEdgeReset + TxUpShiftFactor(1) */
	iowrite8(0U, hw->dmt_base + 0x08c0);
	iowrite8(1U, hw->dmt_base + 0x0803); /* HwAfeSetCtrlEdge(1, 0, 0) */
	iowrite8(0U, hw->dmt_base + 0x0802);
	iowrite8(0U, hw->dmt_base + 0x0806);
	iowrite8(1U, hw->dmt_base + 0x086b);
	iowrite8(0U, hw->dmt_base + 0x086b);
	iowrite8(1U, hw->dmt_base + 0x0805);
	iowrite8(1U, hw->dmt_base + 0x0873);
	iowrite8(1U, hw->dmt_base + 0x0800); /* TxUpShiftFactor = 1 */

	/* 5b. Stok TCIfReset -> HwAfeNcpoControlAndUpdatePerSymAtDmt() */
	if (hw->pll_base) {
		u32 p19, ulj;
		int k;

		for (k = 0; k < 50; k++) {
			if (ioread32(hw->pll_base + ECNT_PLL_FNPLL_STATUS) & BIT(1))
				break;
			udelay(250);
		}
		p19 = ioread32(hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + (0x19U * ECNT_DMT_AFE_BRIDGE_STRIDE));
		iowrite32(p19 & 0x3fffffffU,
			  hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + (0x14U * ECNT_DMT_AFE_BRIDGE_STRIDE));
		iowrite32(((p19 >> 11) & 0x00100000U) | 0x21U,
			  hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + (0x13U * ECNT_DMT_AFE_BRIDGE_STRIDE));
		ulj = ioread32(hw->pll_base + ECNT_PLL_ULJ_CTRL);
		iowrite32(ulj | BIT(24), hw->pll_base + ECNT_PLL_ULJ_CTRL);
	}

	/* 6. Kritik geri okumalar */
	local.p10_00 = ioread32(hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + 0x00U);
	local.p10_05 = ioread32(hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + 0x50U);
	local.p10_0a = ioread32(hw->dmt_base + ECNT_DMT_AFE_BRIDGE_BASE + 0xa0U);
	ecnt_hal_afe_ext_read(hw, 0x01U, &local.rb_01);
	ecnt_hal_afe_ext_read(hw, 0x04U, &local.rb_04);
	ecnt_hal_afe_ext_read(hw, 0x06U, &local.rb_06);
	ecnt_hal_afe_ext_read(hw, 0x09U, &local.rb_09);
	ecnt_hal_afe_ext_read(hw, 0x0aU, &local.rb_0a);
	ecnt_hal_afe_ext_read(hw, 0x12U, &local.rb_12);
	ecnt_hal_afe_ext_read(hw, 0x13U, &local.rb_13);
	ecnt_hal_afe_ext_read(hw, 0x19U, &local.rb_19);
	ecnt_hal_afe_ext_read(hw, 0x1aU, &local.rb_1a);

	if (rpt)
		*rpt = local;
	return local.p5d_err ? -EIO : 0;
}

/*
 * M24: Stok GhsSelectRxAfeGain -> GhsReduceRxGain karsiligi.
 * Tasma (0x0c1c BIT(3) veya AFE peak > 29000) halinde EN7556 0x06 LNA/PGA
 * kazanc nibble'ini kademeli dusurur (0x5f -> 0x3f -> 0x2f -> 0x1f).
 */
int ecnt_afe_reduce_rx_gain_step(struct ecnt_dmt_hw *hw, u8 step)
{
	static const u8 p5d_06_levels[] = { 0x5fU, 0x3fU, 0x2fU, 0x1fU };
	u8 idx = (step < ARRAY_SIZE(p5d_06_levels)) ? step :
		 (u8)(ARRAY_SIZE(p5d_06_levels) - 1U);

	if (!hw || !hw->dmt_base)
		return -EINVAL;
	if (!hw->allow_hw_write)
		return -EPERM;

	return ecnt_afe_ext_write(hw, 0x06U, p5d_06_levels[idx]);
}
