// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_vdsl2.c - Minimal ITU-T G.993.2 (VDSL2 17a) clean-room cekirdegi
 *
 * %100 tam sayi aritmetigi (soft-float / FPU yok).
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/math64.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <stdint.h>
#include <string.h>
typedef uint64_t u64;
typedef int64_t s64;
#endif

#include "econet_dmt_vdsl2.h"

/* ITU-T G.993.2 Annex B 998ADE17 (Profil 17a) - canli Showtime ile kalibre edildi */
static const struct ecnt_vdsl2_band ecnt_17a_bands[] = {
	{ VDSL2_DIR_US,    7,   32 }, /* US0 */
	{ VDSL2_DIR_DS,   33,  870 }, /* DS1 (US1 baslangici 871 -> canli 0x0e00) */
	{ VDSL2_DIR_US,  871, 1205 }, /* US1 (canli olcum: 0x0367..0x04b5) */
	{ VDSL2_DIR_DS, 1206, 1971 }, /* DS2 */
	{ VDSL2_DIR_US, 1972, 2782 }, /* US2 (canli olcum: 0x07b4..0x0ade) */
	{ VDSL2_DIR_DS, 2783, 4095 }, /* DS3 */
};

enum ecnt_vdsl2_dir ecnt_vdsl2_17a_tone_dir(u16 tone_idx)
{
	size_t i;

	for (i = 0; i < sizeof(ecnt_17a_bands) / sizeof(ecnt_17a_bands[0]); i++) {
		if (tone_idx >= ecnt_17a_bands[i].start_tone &&
		    tone_idx <= ecnt_17a_bands[i].end_tone)
			return ecnt_17a_bands[i].dir;
	}
	return VDSL2_DIR_NONE;
}

/* Tam sayi SNR (0.1 dB) -> VDSL2 bitloading (0 veya 2..15 bit/ton) */
u8 ecnt_vdsl2_snr_to_bits(s16 snr_tenth_db, u16 gap_tenth_db, u16 margin_tenth_db)
{
	int eff = (int)snr_tenth_db - (int)gap_tenth_db - (int)margin_tenth_db;
	int bits;

	if (eff < (int)(VDSL2_17A_MIN_BITS_PER_TONE * VDSL2_17A_STEP_TENTH_DB))
		return 0;

	bits = eff / (int)VDSL2_17A_STEP_TENTH_DB;
	if (bits < (int)VDSL2_17A_MIN_BITS_PER_TONE)
		return 0;
	if (bits > (int)VDSL2_17A_MAX_BITS_PER_TONE)
		return (u8)VDSL2_17A_MAX_BITS_PER_TONE;
	return (u8)bits;
}

void ecnt_vdsl2_calc_rate_17a(const s16 *tone_snr_tenth_db, u16 tone_count,
			      u16 margin_tenth_db,
			      struct ecnt_vdsl2_rate_est *out)
{
	u16 i;

	if (!tone_snr_tenth_db || !out)
		return;
	if (tone_count > VDSL2_17A_MAX_TONES)
		tone_count = VDSL2_17A_MAX_TONES;

	memset(out, 0, sizeof(*out));
	for (i = 0; i < tone_count; i++) {
		enum ecnt_vdsl2_dir dir = ecnt_vdsl2_17a_tone_dir(i);
		u8 b;

		if (dir == VDSL2_DIR_NONE)
			continue;
		b = ecnt_vdsl2_snr_to_bits(tone_snr_tenth_db[i],
					   VDSL2_17A_DEFAULT_GAP_TENTH_DB,
					   margin_tenth_db);
		if (!b)
			continue;
		if (dir == VDSL2_DIR_DS) {
			out->ds_bits_sum += b;
			out->ds_active_tones++;
		} else {
			out->us_bits_sum += b;
			out->us_active_tones++;
		}
	}

	/* 4000 DMT sembol/sn -> kbps = bits_sum * 4 */
	out->ds_kbps = out->ds_bits_sum * (VDSL2_17A_SYMBOL_RATE_HZ / 1000U);
	out->us_kbps = out->us_bits_sum * (VDSL2_17A_SYMBOL_RATE_HZ / 1000U);
}

void ecnt_vdsl2_init(struct ecnt_vdsl2_ctx *ctx, u16 margin_tenth_db)
{
	memset(ctx, 0, sizeof(*ctx));
	ctx->state = VDSL2_ST_IDLE;
	ctx->profile_id = 17;
	ctx->snr_margin_tenth_db = margin_tenth_db ? margin_tenth_db : 60; /* 6.0 dB */
}

const char *ecnt_vdsl2_state_name(enum ecnt_vdsl2_state st)
{
	switch (st) {
	case VDSL2_ST_IDLE:		return "IDLE";
	case VDSL2_ST_QUIET1:		return "QUIET1";
	case VDSL2_ST_CH_DISCOVERY:	return "CH_DISCOVERY";
	case VDSL2_ST_TRAINING1:	return "TRAINING1";
	case VDSL2_ST_TRAINING2:	return "TRAINING2";
	case VDSL2_ST_MEDLEY:		return "MEDLEY";
	case VDSL2_ST_CH_ANALYSIS:	return "CH_ANALYSIS";
	case VDSL2_ST_EXCHANGE:		return "EXCHANGE";
	case VDSL2_ST_SHOWTIME:		return "SHOWTIME";
	case VDSL2_ST_LOSS:		return "LOSS";
	default:			return "UNKNOWN";
	}
}

int ecnt_vdsl2_fsm_step(struct ecnt_vdsl2_ctx *ctx, enum ecnt_vdsl2_event ev)
{
	enum ecnt_vdsl2_state prev;

	if (!ctx)
		return -EINVAL;

	prev = ctx->state;
	if (ev == VDSL2_EV_RESET) {
		ecnt_vdsl2_init(ctx, ctx->snr_margin_tenth_db);
		return 0;
	}
	if (ev == VDSL2_EV_LOS) {
		ctx->ptm_link_ready = false;
		ctx->state = VDSL2_ST_LOSS;
		ctx->transitions++;
		return 0;
	}

	switch (ctx->state) {
	case VDSL2_ST_IDLE:
		if (ev == VDSL2_EV_START)
			ctx->state = VDSL2_ST_QUIET1;
		break;
	case VDSL2_ST_QUIET1:
		if (ev == VDSL2_EV_SYNC_OK)
			ctx->state = VDSL2_ST_CH_DISCOVERY;
		break;
	case VDSL2_ST_CH_DISCOVERY:
		if (ev == VDSL2_EV_TEQ_READY)
			ctx->state = VDSL2_ST_TRAINING1;
		break;
	case VDSL2_ST_TRAINING1:
		if (ev == VDSL2_EV_FEQ_READY)
			ctx->state = VDSL2_ST_TRAINING2;
		break;
	case VDSL2_ST_TRAINING2:
		if (ev == VDSL2_EV_MEDLEY_DONE)
			ctx->state = VDSL2_ST_MEDLEY;
		break;
	case VDSL2_ST_MEDLEY:
		if (ev == VDSL2_EV_SYNC_OK)
			ctx->state = VDSL2_ST_CH_ANALYSIS;
		break;
	case VDSL2_ST_CH_ANALYSIS:
		if (ev == VDSL2_EV_SOC_EXCHANGE_OK)
			ctx->state = VDSL2_ST_EXCHANGE;
		break;
	case VDSL2_ST_EXCHANGE:
		if (ev == VDSL2_EV_SOC_EXCHANGE_OK) {
			ctx->state = VDSL2_ST_SHOWTIME;
			ctx->ptm_link_ready = true;
		}
		break;
	case VDSL2_ST_LOSS:
		if (ev == VDSL2_EV_START)
			ctx->state = VDSL2_ST_QUIET1;
		break;
	case VDSL2_ST_SHOWTIME:
		break;
	}

	if (ctx->state != prev)
		ctx->transitions++;
	return 0;
}


/* M31: 16-bit signed kompleks (Re, Im) DiagRAM degerinden tam sayi guc (Re^2 + Im^2) */
u32 ecnt_vdsl2_iq_pwr(u32 iq_packed)
{
	s16 re = (s16)(iq_packed >> 16);
	s16 im = (s16)(iq_packed & 0xffffU);
	long p = (long)re * (long)re + (long)im * (long)im;

	return (p < 0) ? 0U : (u32)p;
}

/* M31/M35r: Stok Vdsl2SocMsgByteCheck(rep=4) bayt + bit-bazli cogunluk oylamasi */
u8 ecnt_vdsl2_soc_vote4(const u8 b[4], bool *valid)
{
	u8 out = 0U;
	int bit, ties = 0;

	if (valid)
		*valid = false;
	if (!b)
		return 0U;
	if (b[0] == b[1] || b[0] == b[2] || b[0] == b[3]) {
		if (valid)
			*valid = true;
		return b[0];
	}
	if (b[1] == b[2] || b[1] == b[3]) {
		if (valid)
			*valid = true;
		return b[1];
	}
	if (b[2] == b[3]) {
		if (valid)
			*valid = true;
		return b[2];
	}
	/* 4 kopya farkliysa bit-bazli 3/4 cogunluk oylamasi (tek-bit hatalarini kurtarir!) */
	for (bit = 0; bit < 8; bit++) {
		int ones = ((b[0] >> bit) & 1U) + ((b[1] >> bit) & 1U) +
			   ((b[2] >> bit) & 1U) + ((b[3] >> bit) & 1U);
		if (ones >= 3) {
			out |= (u8)(1U << bit);
		} else if (ones == 2) {
			ties++;
			if ((b[3] >> bit) & 1U)
				out |= (u8)(1U << bit);
		}
	}
	if (ties <= 1) {
		if (valid)
			*valid = true;
		return out;
	}
	return 0xffU;
}

u16 ecnt_vdsl2_soc_fcs16(const u8 *data, size_t len)
{
	u16 crc = 0xffffU;
	size_t i;

	for (i = 0; i < len; i++) {
		u8 bit;

		crc ^= data[i];
		for (bit = 0; bit < 8U; bit++) {
			if (crc & 1U)
				crc = (crc >> 1) ^ 0x8408U;
			else
				crc >>= 1;
		}
	}
	return (u16)~crc;
}

bool ecnt_vdsl2_soc_fcs16_verify(const u8 *frame_with_fcs, size_t total_len)
{
	u16 calc, got;

	if (!frame_with_fcs || total_len < 4U)
		return false;
	calc = ecnt_vdsl2_soc_fcs16(frame_with_fcs, total_len - 2U);
	got = (u16)frame_with_fcs[total_len - 2U] |
	      ((u16)frame_with_fcs[total_len - 1U] << 8);
	return calc == got;
}

void ecnt_vdsl2_soc_rx_init(struct ecnt_vdsl2_soc_rx *rx)
{
	if (rx)
		memset(rx, 0, sizeof(*rx));
}

int ecnt_vdsl2_soc_rx_push(struct ecnt_vdsl2_soc_rx *rx, u8 octet)
{
	if (!rx)
		return -EINVAL;

	if (octet == VDSL2_SOC_FLAG_OCTET) {
		int ret = 0;

		rx->flags_seen++;
		if (rx->in_frame && rx->cur_len >= 4U) {
			if (ecnt_vdsl2_soc_fcs16_verify(rx->cur, rx->cur_len)) {
				rx->fcs_ok_count++;
				if (rx->ok_count < VDSL2_SOC_MAX_OK_FRAMES) {
					memcpy(rx->ok_frames[rx->ok_count],
					       rx->cur, rx->cur_len);
					rx->ok_lens[rx->ok_count] = rx->cur_len;
					rx->ok_count++;
				}
				ret = 1;
			} else {
				rx->bad_fcs_count++;
			}
		}
		rx->in_frame = true;
		rx->esc_next = false;
		rx->cur_len = 0U;
		return ret;
	}

	if (!rx->in_frame) {
		if (octet == VDSL2_SOC_IDLE_OCTET)
			rx->idle_seen++;
		return 0;
	}

	if (rx->cur_len == 0U && octet == VDSL2_SOC_IDLE_OCTET) {
		rx->idle_seen++;
		return 0;
	}

	if (octet == VDSL2_SOC_ESC_OCTET) {
		rx->esc_next = true;
		return 0;
	}
	if (rx->esc_next) {
		octet ^= 0x20U;
		rx->esc_next = false;
	}
	if (rx->cur_len < VDSL2_SOC_MAX_FRAME_BYTES) {
		rx->cur[rx->cur_len++] = octet;
	} else {
		/* Cerceve tasti -> sifirla */
		rx->in_frame = false;
		rx->cur_len = 0U;
	}
	return 0;
}

const char *ecnt_vdsl2_soc_msg_name(u8 msg_id)
{
	switch (msg_id) {
	case VDSL2_SOC_MSG_O_SIGNATURE:	return "O-SIGNATURE";
	case VDSL2_SOC_MSG_O_UPDATE:	return "O-UPDATE";
	case VDSL2_SOC_MSG_O_MSG1:	return "O-MSG1";
	case VDSL2_SOC_MSG_O_TPS:	return "O-TPS";
	case VDSL2_SOC_MSG_O_PMS:	return "O-PMS";
	case VDSL2_SOC_MSG_O_PMD:	return "O-PMD";
	case VDSL2_SOC_MSG_R_MSG1:	return "R-MSG1";
	case VDSL2_SOC_MSG_R_UPDATE:	return "R-UPDATE";
	case VDSL2_SOC_MSG_R_MSG2:	return "R-MSG2";
	case VDSL2_SOC_MSG_R_PMS:	return "R-PMS";
	case VDSL2_SOC_MSG_R_PMD:	return "R-PMD";
	default:			return "SOC-OTHER";
	}
}

/* M35: Stok Vdsl2QamGainTransToExpFormat() birebir integer karsiligi */
u16 ecnt_vdsl2_qam_gain_to_exp(u16 linear_gain)
{
	u16 exp = 0U;
	u32 g = linear_gain;

	if (g < 512U)
		return (u16)(g & 0x01ffU);

	exp = 1U;
	g >>= 1;
	while (g >= 512U && exp < 7U) {
		g >>= 1;
		exp++;
	}
	return (u16)(((exp & 7U) << 9) | (g & 0x01ffU));
}

/* M35: Stok HwSymGenVdsl2Signal() 0x0500 komut kelimesi */
u32 ecnt_vdsl2_symgen_cmd(u8 state_type, u16 sym_len, bool toggle_cp,
			  bool toggle_ta, u8 flags_29_30, bool toggle_pg)
{
	u32 cmd = 0x00800000U;

	cmd |= (u32)(state_type & 0x3fU);
	cmd |= ((u32)sym_len & 0xffffU) << 6;
	cmd |= ((u32)(flags_29_30 & 0x03U)) << 29;
	if (toggle_cp)
		cmd |= (1U << 22);
	if (toggle_ta)
		cmd |= (1U << 24);
	if (toggle_pg)
		cmd |= (1U << 31);
	return cmd;
}

static size_t ecnt_vdsl2_hdlc_put(u8 b, u8 *out, size_t pos, size_t cap)
{
	if (b == VDSL2_SOC_FLAG_OCTET || b == VDSL2_SOC_ESC_OCTET) {
		if (pos + 2U > cap)
			return 0U;
		out[pos++] = VDSL2_SOC_ESC_OCTET;
		out[pos++] = (u8)(b ^ 0x20U);
		return pos;
	}
	if (pos + 1U > cap)
		return 0U;
	out[pos++] = b;
	return pos;
}

/* M35/A3: Stok Vdsl2TxSocSend + Vdsl2TxQFcsCal (0x7e flag olmadan raw body + FCS16-LE + escape) */
size_t ecnt_vdsl2_soc_hdlc_encode_raw(const u8 *body, size_t body_len,
				      u8 *out, size_t out_cap)
{
	size_t i, pos = 0U;
	u16 fcs;

	if (!body || !out || body_len == 0U || out_cap < body_len + 2U)
		return 0U;

	for (i = 0U; i < body_len; i++) {
		pos = ecnt_vdsl2_hdlc_put(body[i], out, pos, out_cap);
		if (!pos)
			return 0U;
	}
	fcs = ecnt_vdsl2_soc_fcs16(body, body_len);
	pos = ecnt_vdsl2_hdlc_put((u8)(fcs & 0xffU), out, pos, out_cap);
	if (!pos)
		return 0U;
	pos = ecnt_vdsl2_hdlc_put((u8)(fcs >> 8), out, pos, out_cap);
	if (!pos)
		return 0U;
	return pos;
}

/* M35: ITU-T G.993.2 Section 12.2.3 SOC HDLC cerceveleme (0x7e + escape + FCS16-LE + 0x7e) */
size_t ecnt_vdsl2_soc_hdlc_encode(const u8 *body, size_t body_len,
				  u8 *out, size_t out_cap)
{
	size_t raw_len;

	if (!body || !out || body_len == 0U || out_cap < body_len + 4U)
		return 0U;

	out[0] = VDSL2_SOC_FLAG_OCTET;
	raw_len = ecnt_vdsl2_soc_hdlc_encode_raw(body, body_len, out + 1U, out_cap - 2U);
	if (!raw_len)
		return 0U;
	out[1U + raw_len] = VDSL2_SOC_FLAG_OCTET;
	return raw_len + 2U;
}

static void ecnt_vdsl2_get_3oct_2x12(const u8 *in, u16 *d0, u16 *d1)
{
	/* Stok Vdsl2RxGet3Octet2DataLongMsg: d0 = ((b1&0xf)<<8)|b2, d1 = (b0<<4)|(b1>>4) */
	*d0 = (u16)((((u16)in[1] & 0x0fU) << 8) | (u16)in[2]);
	*d1 = (u16)(((u16)in[0] << 4) | ((u16)in[1] >> 4));
}

static size_t ecnt_vdsl2_put_3oct_2x12(u16 d0, u16 d1, u8 *out, size_t pos, size_t cap)
{
	/* Stok Vdsl2TxAdd3Octet2DataLongMsg: d1[11:4], (d1[3:0]<<4)|d0[11:8], d0[7:0] */
	if (pos + 3U > cap)
		return 0U;
	out[pos++] = (u8)((d1 >> 4) & 0xffU);
	out[pos++] = (u8)(((d1 & 0x0fU) << 4) | ((d0 >> 8) & 0x0fU));
	out[pos++] = (u8)(d0 & 0xffU);
	return pos;
}

static u16 ecnt_vdsl2_get_be16(const u8 *in)
{
	return (u16)(((u16)in[0] << 8) | (u16)in[1]);
}

static u32 ecnt_isqrt64(u64 x)
{
	u64 op = x;
	u64 res = 0ULL;
	u64 one = 1ULL << 62;

	while (one > op)
		one >>= 2;
	while (one != 0ULL) {
		if (op >= res + one) {
			op -= res + one;
			res = (res >> 1) + one;
		} else {
			res >>= 1;
		}
		one >>= 2;
	}
	return (u32)res;
}

static u64 ecnt_vdsl2_div_u64(u64 n, u32 d)
{
#ifdef __KERNEL__
	u64 q = n;

	do_div(q, d);
	return q;
#else
	return n / (u64)d;
#endif
}

/* Canli Annex B 17a O-SIGNATURE (195B) varsayilan parametre tablosu */
static const struct ecnt_vdsl2_osig_info ecnt_default_osig = {
	.valid = true,
	.rev = 3U,
	.n_ds_bands = 3U,
	.ds_band_start = { 33U, 1216U, 2793U },
	.ds_band_stop  = { 859U, 1961U, 3959U },
	.n_us_bands = 3U,
	.us_band_start = { 7U, 871U, 1972U },
	.us_band_stop  = { 32U, 1205U, 2782U },
	.n_us_psd_bp = 15U,
	.us_psd_bp = {
		{    1U, 435U }, {    6U, 435U }, {    7U, 935U },
		{   32U, 935U }, {   33U, 435U }, {  870U, 435U },
		{  871U, 888U }, { 1205U, 873U }, { 1206U, 435U },
		{ 1971U, 435U }, { 1972U, 852U }, { 2319U, 845U },
		{ 2782U, 845U }, { 2783U, 435U }, { 4095U, 435U },
	},
	.max_nom_psd_ds = 491U,
	.max_nom_atp_us = 145U,
	.n_upbo = 2U,
	.upbo = {
		{ 1650U, 1020U },
		{ 1650U,  615U },
	},
	.kl0_ref = { 0U, 0U, 0U, 0U },
};

/*
 * Stok Vdsl2OSignatureParseTask birebir uyumlu, sinir kontrollu O-SIGNATURE ayristirici.
 * 193B govde veya 195B (FCS-16 dahil) cerceve kabul eder.
 */
int ecnt_vdsl2_parse_o_signature(const u8 *frame, size_t len,
				 struct ecnt_vdsl2_osig_info *out)
{
	size_t body_len, p = 3U;
	u8 n_ds_bands, n_us_bands, n_ds_psd, n_us_psd, n_ds_tx_psd, n_upbo;
	u8 n_x, n_y, n_kl0 = 0U, i;
	u16 d0, d1;

	if (!frame || !out || len < 16U)
		return -EINVAL;
	if (frame[0] != 0x01U || frame[1] != 0x11U ||
	    frame[2] != VDSL2_SOC_MSG_O_SIGNATURE)
		return -EINVAL;

	memset(out, 0, sizeof(*out));

	body_len = len;
	if (len >= 7U && ecnt_vdsl2_soc_fcs16_verify(frame, len))
		body_len = len - 2U;

	/* N_ds_bands */
	if (p >= body_len)
		return -EINVAL;
	n_ds_bands = frame[p++];
	if (n_ds_bands > 64U || p + (size_t)n_ds_bands * 3U > body_len)
		return -EINVAL;
	for (i = 0U; i < n_ds_bands; i++) {
		ecnt_vdsl2_get_3oct_2x12(&frame[p], &d0, &d1);
		p += 3U;
		if (i < 5U) {
			out->ds_band_start[i] = d0;
			out->ds_band_stop[i] = d1;
		}
	}
	out->n_ds_bands = (n_ds_bands <= 5U) ? n_ds_bands : 5U;

	/* N_us_bands */
	if (p >= body_len)
		return -EINVAL;
	n_us_bands = frame[p++];
	if (n_us_bands > 64U || p + (size_t)n_us_bands * 3U > body_len)
		return -EINVAL;
	for (i = 0U; i < n_us_bands; i++) {
		ecnt_vdsl2_get_3oct_2x12(&frame[p], &d0, &d1);
		p += 3U;
		if (i < 5U) {
			out->us_band_start[i] = d0;
			out->us_band_stop[i] = d1;
		}
	}
	out->n_us_bands = (n_us_bands <= 5U) ? n_us_bands : 5U;

	/* N_ds_psd (atla) */
	if (p >= body_len)
		return -EINVAL;
	n_ds_psd = frame[p++];
	if (p + (size_t)n_ds_psd * 3U > body_len)
		return -EINVAL;
	p += (size_t)n_ds_psd * 3U;

	/* N_us_psd */
	if (p >= body_len)
		return -EINVAL;
	n_us_psd = frame[p++];
	if (p + (size_t)n_us_psd * 3U > body_len)
		return -EINVAL;
	for (i = 0U; i < n_us_psd; i++) {
		ecnt_vdsl2_get_3oct_2x12(&frame[p], &d0, &d1);
		p += 3U;
		if (i < 32U) {
			out->us_psd_bp[i].tone = d0;
			out->us_psd_bp[i].psd = d1;
		}
	}
	out->n_us_psd_bp = (n_us_psd <= 32U) ? n_us_psd : 32U;

	/* N_ds_tx_psd (atla) */
	if (p >= body_len)
		return -EINVAL;
	n_ds_tx_psd = frame[p++];
	if (p + (size_t)n_ds_tx_psd * 3U > body_len)
		return -EINVAL;
	p += (size_t)n_ds_tx_psd * 3U;

	/* MAXNOMPSDds + MAXNOMATPus */
	if (p + 5U > body_len)
		return -EINVAL;
	out->max_nom_psd_ds = ecnt_vdsl2_get_be16(&frame[p]);
	p += 2U;
	out->max_nom_atp_us = ecnt_vdsl2_get_be16(&frame[p]);
	p += 2U;

	/* N_upbo */
	n_upbo = frame[p++];
	if (p + (size_t)n_upbo * 3U > body_len)
		return -EINVAL;
	for (i = 0U; i < n_upbo; i++) {
		ecnt_vdsl2_get_3oct_2x12(&frame[p], &d0, &d1);
		p += 3U;
		if (i < 4U) {
			out->upbo[i].a_raw = d0;
			out->upbo[i].b_raw = d1;
		}
	}
	out->n_upbo = (n_upbo <= 4U) ? n_upbo : 4U;

	/* Kuyruk alanlari: 3x u16 + u8 + 2x u16 + n_x (12B) + n_x*3B + u8 + n_y + n_y*3B + n_kl0 */
	if (p + 12U <= body_len) {
		p += 11U;
		n_x = frame[p++];
		if (p + (size_t)n_x * 3U > body_len)
			return -EINVAL;
		p += (size_t)n_x * 3U;

		if (p + 2U <= body_len) {
			p += 1U; /* y1 */
			n_y = frame[p++];
			if (p + (size_t)n_y * 3U > body_len)
				return -EINVAL;
			p += (size_t)n_y * 3U;

			if (p < body_len) {
				n_kl0 = frame[p++];
				if (p + (size_t)n_kl0 * 2U > body_len)
					return -EINVAL;
				for (i = 0U; i < n_kl0; i++) {
					u16 v = ecnt_vdsl2_get_be16(&frame[p]);

					p += 2U;
					if (i < 4U)
						out->kl0_ref[i] = v;
				}
			}
		}
	}

	/* O-SIGNATURE icinde ayri rev bayti yok; G.HS'ten gelir (n_kl0 >= 2 -> Rev 3 < 5) */
	out->rev = (n_kl0 >= 2U) ? 3U : (n_kl0 ? 2U : 1U);
	out->valid = true;
	return 0;
}

static u16 ecnt_vdsl2_clamp_kl0(u16 kl0_tenth_db)
{
	if (kl0_tenth_db < 18U)
		return 18U;
	if (kl0_tenth_db > 1280U)
		return 1280U;
	return kl0_tenth_db;
}

/* Stok Vdsl2UpboMaskCalc + Vdsl2SocTxPSD (0x81) %100 tam sayi karsiligi */
static u16 ecnt_vdsl2_calc_upbo_psd(const struct ecnt_vdsl2_osig_info *osig,
				    u16 tone, u16 osig_psd,
				    u16 kl0_clamped, u16 max_psd_desc,
				    bool upbo_enable)
{
	u32 cap = (max_psd_desc < 1400U) ? (u32)(1400U - max_psd_desc) : 0U;
	u32 m = (osig_psd < cap) ? (u32)osig_psd : cap;
	bool apply_upbo = false;
	u8 skip_us0, i;
	int upbo_idx = -1;

	if (upbo_enable && osig->n_us_bands > 0U && osig->n_upbo > 0U) {
		skip_us0 = (osig->us_band_stop[0] < 129U) ? 1U : 0U;
		for (i = 0U; i < osig->n_us_bands; i++) {
			if (tone >= osig->us_band_start[i] &&
			    tone <= osig->us_band_stop[i]) {
				if (i >= skip_us0) {
					int idx = (int)i - (int)skip_us0;

					if (idx < (int)osig->n_upbo)
						upbo_idx = idx;
				}
				break;
			}
		}
		if (upbo_idx >= 0 && osig->kl0_ref[upbo_idx] == 0U)
			apply_upbo = true;
	}

	if (apply_upbo) {
		u16 a_raw = osig->upbo[upbo_idx].a_raw;
		u16 b_raw = osig->upbo[upbo_idx].b_raw;
		/* f_MHz = tone * 43125 / 1e7 -> sqrt(f_MHz) * 1e6 = isqrt64(tone * 4312500000) */
		u32 sq_u = ecnt_isqrt64((u64)tone * 4312500000ULL);
		/* upbo_mask = floor((-a - b*sqrt(f) + kl0*sqrt(f) + 3.5 + 140.0) * 10.0)
		 * a = 40.0 + a_raw/100, b = b_raw/100, kl0 = kl0_clamped/10 (1e7 olcegi) */
		s64 num = 10350000000LL - (s64)a_raw * 1000000LL +
			  ((s64)kl0_clamped * 10LL - (s64)b_raw) * (s64)sq_u;
		u32 upbo_mask = (num <= 0LL) ? 0U :
				(u32)ecnt_vdsl2_div_u64((u64)num, 10000000U);

		if (upbo_mask < m)
			m = upbo_mask;
	}

	return (m > 35U) ? (u16)(m - 35U) : 0U;
}

/*
 * ITU-T G.993.2 Table 12-27 R-MSG1 (msg_id=0x81) govdesi (stok Vdsl2TxSocSend +
 * Vdsl2RMsg1Gen + Vdsl2RMsg1InsertQ birebir alan sirasi ve TONE/PSD sirasi):
 *   [0]      0x01 (SOC HDR)
 *   [1]      0x11 (total_segs=1, cur_seg=1)
 *   [2]      0x81 (R-MSG1)
 *   [3..4]   kl0 (0.1 dB, BE, clamped 18..1280)
 *   [5..6]   max_psd_desc = 495 (0x01ef, BE)
 *   [7]      n_us_psd_bp (canli 17a: 15)
 *   ...      n_us_psd_bp * 3B (d0=tone, d1=out_psd)
 *   [+0]     n_pilots (1: pilot=502 = 0x01f6)
 *   [+1..3]  3B packed (d0=502, d1=0)
 *   [+4..5]  ta = 0 (BE)
 *   [+6]     tx_win_param = 0xe0 (-32)
 *   [+7]     win_len_type = 5
 *   [+8..9]  cp_len = 320 (0x0140, BE)
 *   [+10..11] rev >= 5 ise 0x00, 0x00 (rev < 5 icin toplam govde = 63B)
 */
size_t ecnt_vdsl2_build_r_msg1_from_osig(const struct ecnt_vdsl2_osig_info *osig,
					 u16 kl0_tenth_db, u16 max_psd_desc,
					 bool upbo_enable, u8 tx_win_param,
					 u16 cp_len, u8 *out, size_t out_cap)
{
	const struct ecnt_vdsl2_osig_info *src = osig ? osig : &ecnt_default_osig;
	size_t pos = 0U, need;
	u16 kl0_clamped;
	u8 n_bp, i;

	if (!out || !src->valid)
		return 0U;

	if (max_psd_desc == 0U)
		max_psd_desc = 495U;
	if (tx_win_param == 0U)
		tx_win_param = 0xe0U;
	if (cp_len == 0U)
		cp_len = 320U;

	kl0_clamped = ecnt_vdsl2_clamp_kl0(kl0_tenth_db);
	n_bp = (src->n_us_psd_bp <= 32U) ? src->n_us_psd_bp : 32U;
	need = 3U + 2U + 2U + 1U + (size_t)n_bp * 3U + 1U + 3U + 2U + 1U + 1U + 2U +
	       ((src->rev >= 5U) ? 2U : 0U);
	if (out_cap < need)
		return 0U;

	out[pos++] = 0x01U;
	out[pos++] = 0x11U;
	out[pos++] = VDSL2_SOC_MSG_R_MSG1;
	out[pos++] = (u8)(kl0_clamped >> 8);
	out[pos++] = (u8)(kl0_clamped & 0xffU);
	out[pos++] = (u8)(max_psd_desc >> 8);
	out[pos++] = (u8)(max_psd_desc & 0xffU);

	out[pos++] = n_bp;
	for (i = 0U; i < n_bp; i++) {
		u16 tone = src->us_psd_bp[i].tone;
		u16 psd = ecnt_vdsl2_calc_upbo_psd(src, tone,
						   src->us_psd_bp[i].psd,
						   kl0_clamped, max_psd_desc,
						   upbo_enable);
		/* Stok Vdsl2RMsg1InsertQ: d0 = tone (alt 12b), d1 = out_psd (ust 12b) */
		pos = ecnt_vdsl2_put_3oct_2x12(tone, psd, out, pos, out_cap);
		if (!pos)
			return 0U;
	}

	/* 1 Pilot tonu: 502 (0x01f6 - stok R[016]) */
	out[pos++] = 1U;
	pos = ecnt_vdsl2_put_3oct_2x12(502U, 0U, out, pos, out_cap);
	if (!pos)
		return 0U;

	/* TA(2B) + tx_win_param(1B) + win_len_type(1B) + cp_len(2B) */
	out[pos++] = 0x00U;
	out[pos++] = 0x00U;
	out[pos++] = tx_win_param;
	out[pos++] = 5U;
	out[pos++] = (u8)(cp_len >> 8);
	out[pos++] = (u8)(cp_len & 0xffU);

	if (src->rev >= 5U) {
		out[pos++] = 0x00U;
		out[pos++] = 0x00U;
	}
	return pos;
}

size_t ecnt_vdsl2_build_r_msg1_body(u16 kl0_tenth_db, u16 max_psd_desc,
				    u8 tx_win_param, u16 cp_len,
				    u8 *out, size_t out_cap)
{
	return ecnt_vdsl2_build_r_msg1_from_osig(NULL, kl0_tenth_db, max_psd_desc,
						 true, tx_win_param, cp_len,
						 out, out_cap);
}
