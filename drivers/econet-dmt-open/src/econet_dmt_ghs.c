// SPDX-License-Identifier: GPL-2.0
/*
 * econet_dmt_ghs.c - Standart ITU-T G.994.1 (G.hs) clean-room protokol cekirdegi
 *
 * Donanim bagimsizdir: ust katman (Linux cekirdek surucusu veya host birim testi)
 * bu modulu cagirarak HDLC/FCS-16 cercevelerini kodlar/cozer ve CPE el sikisma
 * durum makinesini yurutur.
 */

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#include "econet_dmt_ghs.h"

/* ITU-T G.994.1 / ISO 3309 reflected CRC-16-CCITT (poly 0x8408) */
u16 ecnt_ghs_fcs16(const u8 *data, size_t len)
{
	u16 fcs = GHS_FCS_INIT;
	size_t i;
	int b;

	for (i = 0; i < len; i++) {
		fcs ^= data[i];
		for (b = 0; b < 8; b++) {
			if (fcs & 1U)
				fcs = (fcs >> 1) ^ 0x8408U;
			else
				fcs >>= 1;
		}
	}
	return (u16)(~fcs);
}

bool ecnt_ghs_fcs16_verify(const u8 *frame_with_fcs, size_t total_len)
{
	u16 fcs = GHS_FCS_INIT;
	size_t i;
	int b;

	if (!frame_with_fcs || total_len < 3)
		return false;

	for (i = 0; i < total_len; i++) {
		fcs ^= frame_with_fcs[i];
		for (b = 0; b < 8; b++) {
			if (fcs & 1U)
				fcs = (fcs >> 1) ^ 0x8408U;
			else
				fcs >>= 1;
		}
	}
	return fcs == GHS_FCS_GOOD;
}

/*
 * Basitlestirilmis G.994.1 cerceve bicimi (prototip M2/M3):
 *   [0]      : msg_type
 *   [1]      : revision
 *   [2]      : caps (bitmask: VDSL2 / ADSL2+ / G.INP)
 *   [3]      : country_id
 *   [4]      : payload_len
 *   [5..5+n] : opsiyonel ham ITU-T TLV payload
 *   [son 2]  : FCS-16 (LSB first - HDLC standardi)
 */
int ecnt_ghs_encode_frame(const struct ecnt_ghs_frame *f, u8 *out,
			  size_t out_cap, size_t *out_len)
{
	size_t body_len;
	u16 fcs;

	if (!f || !out || !out_len)
		return -EINVAL;
	if (f->payload_len > GHS_MAX_FRAME_LEN)
		return -EMSGSIZE;

	body_len = 5U + f->payload_len;
	if (out_cap < body_len + 2U)
		return -ENOSPC;

	out[0] = f->msg_type;
	out[1] = f->revision;
	out[2] = f->caps;
	out[3] = f->country_id;
	out[4] = f->payload_len;
	if (f->payload_len)
		memcpy(&out[5], f->payload, f->payload_len);

	fcs = ecnt_ghs_fcs16(out, body_len);
	out[body_len] = (u8)(fcs & 0xffU);
	out[body_len + 1U] = (u8)((fcs >> 8) & 0xffU);
	*out_len = body_len + 2U;
	return 0;
}

int ecnt_ghs_decode_frame(const u8 *raw, size_t raw_len,
			  struct ecnt_ghs_frame *out)
{
	u8 plen;

	if (!raw || !out || raw_len < 7U)
		return -EINVAL;
	if (!ecnt_ghs_fcs16_verify(raw, raw_len))
		return -EBADMSG;

	plen = raw[4];
	if ((size_t)plen + 7U != raw_len || plen > GHS_MAX_FRAME_LEN)
		return -EPROTO;

	memset(out, 0, sizeof(*out));
	out->msg_type = raw[0];
	out->revision = raw[1];
	out->caps = raw[2];
	out->country_id = raw[3];
	out->payload_len = plen;
	if (plen)
		memcpy(out->payload, &raw[5], plen);
	return 0;
}

/*
 * ITU-T G.994.1 minimal Standart Bilgi Alani (SPar(1)/NPar(2)) TLV kodlama.
 * Bicim: [0x81=SPar1_tag, spar1, 0x82=NPar2_tag, npar2] (4 bayt).
 */
int ecnt_ghs_build_std_tlv(u8 spar1, u8 npar2, u8 *out, size_t out_cap,
			   size_t *out_len)
{
	if (!out || !out_len)
		return -EINVAL;
	if (out_cap < 4U)
		return -ENOSPC;
	out[0] = 0x81U;
	out[1] = spar1;
	out[2] = 0x82U;
	out[3] = npar2;
	*out_len = 4U;
	return 0;
}

int ecnt_ghs_parse_std_tlv(const u8 *in, size_t len, u8 *spar1, u8 *npar2)
{
	size_t i = 0;
	bool got1 = false, got2 = false;

	if (!in || !spar1 || !npar2)
		return -EINVAL;
	while (i + 1U < len) {
		if (in[i] == 0x81U) {
			*spar1 = in[i + 1U];
			got1 = true;
		} else if (in[i] == 0x82U) {
			*npar2 = in[i + 1U];
			got2 = true;
		}
		i += 2U;
	}
	return (got1 && got2) ? 0 : -ENODATA;
}

static void ecnt_ghs_queue_tx(struct ecnt_ghs_ctx *ctx, u8 msg_type, u8 caps)
{
	u8 spar1 = 0, npar2 = 0;
	size_t tlen = 0;

	memset(&ctx->tx_frame, 0, sizeof(ctx->tx_frame));
	ctx->tx_frame.msg_type = msg_type;
	ctx->tx_frame.revision = GHS_STD_ID_REVISION;
	ctx->tx_frame.caps = caps;
	if (msg_type == GHS_MSG_CLR || msg_type == GHS_MSG_ACK1) {
		if (caps & GHS_CAP_VDSL2) {
			spar1 |= GHS_SPAR1_G993_2_VDSL2;
			npar2 |= GHS_NPAR2_PROFILE_17A | GHS_NPAR2_PTM_TC;
		}
		if (caps & GHS_CAP_ADSL2PLUS)
			spar1 |= GHS_SPAR1_G992_5_ADSL2P;
		if (!ecnt_ghs_build_std_tlv(spar1, npar2, ctx->tx_frame.payload,
					    sizeof(ctx->tx_frame.payload), &tlen))
			ctx->tx_frame.payload_len = (u8)tlen;
	}
	ctx->last_tx_msg = msg_type;
	ctx->tx_pending = true;
}

void ecnt_ghs_init(struct ecnt_ghs_ctx *ctx, u8 local_caps, u8 max_retries)
{
	memset(ctx, 0, sizeof(*ctx));
	ctx->state = GHS_STATE_IDLE;
	ctx->local_caps = local_caps;
	ctx->max_retries = max_retries ? max_retries : 3;
}

const char *ecnt_ghs_state_name(enum ecnt_ghs_state st)
{
	switch (st) {
	case GHS_STATE_IDLE:		return "IDLE";
	case GHS_STATE_R_TONES_REQ:	return "R_TONES_REQ";
	case GHS_STATE_C_TONES_WAIT:	return "C_TONES_WAIT";
	case GHS_STATE_RX_CL:		return "RX_CL";
	case GHS_STATE_TX_CLR:		return "TX_CLR";
	case GHS_STATE_RX_MS:		return "RX_MS";
	case GHS_STATE_TX_ACK:		return "TX_ACK";
	case GHS_STATE_HANDOFF_VDSL2:	return "HANDOFF_VDSL2";
	case GHS_STATE_HANDOFF_ADSL2:	return "HANDOFF_ADSL2";
	case GHS_STATE_FAILED:		return "FAILED";
	default:			return "UNKNOWN";
	}
}

int ecnt_ghs_fsm_step(struct ecnt_ghs_ctx *ctx, enum ecnt_ghs_event ev,
		      const struct ecnt_ghs_frame *rx)
{
	if (!ctx)
		return -EINVAL;

	ctx->tx_pending = false;

	if (ev == GHS_EV_RESET) {
		ecnt_ghs_init(ctx, ctx->local_caps, ctx->max_retries);
		return 0;
	}

	if (ev == GHS_EV_TIMEOUT) {
		if (++ctx->retries >= ctx->max_retries) {
			ctx->state = GHS_STATE_FAILED;
			return -ETIMEDOUT;
		}
		ctx->state = GHS_STATE_R_TONES_REQ;
		return 0;
	}

	switch (ctx->state) {
	case GHS_STATE_IDLE:
		if (ev == GHS_EV_START) {
			ctx->retries = 0;
			ctx->state = GHS_STATE_R_TONES_REQ;
		}
		break;

	case GHS_STATE_R_TONES_REQ:
		if (ev == GHS_EV_TONE_TX_DONE)
			ctx->state = GHS_STATE_C_TONES_WAIT;
		break;

	case GHS_STATE_C_TONES_WAIT:
		if (ev == GHS_EV_C_TONES_DETECTED)
			ctx->state = GHS_STATE_RX_CL;
		break;

	case GHS_STATE_RX_CL:
		if (ev == GHS_EV_FRAME_RX && rx) {
			ctx->last_rx_msg = rx->msg_type;
			if (rx->msg_type == GHS_MSG_CL) {
				ctx->peer_caps = rx->caps;
				ecnt_ghs_queue_tx(ctx, GHS_MSG_CLR,
						  ctx->local_caps & rx->caps);
				ctx->state = GHS_STATE_TX_CLR;
			} else if (rx->msg_type == GHS_MSG_NAK_EF ||
				   rx->msg_type == GHS_MSG_NAK_NR) {
				ctx->state = GHS_STATE_R_TONES_REQ;
			}
		}
		break;

	case GHS_STATE_TX_CLR:
		if (ev == GHS_EV_TONE_TX_DONE)
			ctx->state = GHS_STATE_RX_MS;
		break;

	case GHS_STATE_RX_MS:
		if (ev == GHS_EV_FRAME_RX && rx) {
			ctx->last_rx_msg = rx->msg_type;
			if (rx->msg_type == GHS_MSG_MS) {
				u8 common = rx->caps & ctx->local_caps;

				if (!common) {
					ecnt_ghs_queue_tx(ctx, GHS_MSG_NAK_NS, 0);
					ctx->state = GHS_STATE_FAILED;
					return -EPROTONOSUPPORT;
				}
				ctx->selected_mode =
					(common & GHS_CAP_VDSL2) ? GHS_CAP_VDSL2 :
					(common & GHS_CAP_ADSL2PLUS) ? GHS_CAP_ADSL2PLUS : 0;
				ecnt_ghs_queue_tx(ctx, GHS_MSG_ACK1, common);
				ctx->state = GHS_STATE_TX_ACK;
			} else if (rx->msg_type == GHS_MSG_NAK_NS ||
				   rx->msg_type == GHS_MSG_NAK_CD) {
				ctx->state = GHS_STATE_FAILED;
				return -ECONNABORTED;
			}
		}
		break;

	case GHS_STATE_TX_ACK:
		if (ev == GHS_EV_TONE_TX_DONE) {
			if (ctx->selected_mode == GHS_CAP_VDSL2)
				ctx->state = GHS_STATE_HANDOFF_VDSL2;
			else if (ctx->selected_mode == GHS_CAP_ADSL2PLUS)
				ctx->state = GHS_STATE_HANDOFF_ADSL2;
			else
				ctx->state = GHS_STATE_FAILED;
		}
		break;

	case GHS_STATE_HANDOFF_VDSL2:
	case GHS_STATE_HANDOFF_ADSL2:
	case GHS_STATE_FAILED:
		break;
	}

	return 0;
}

/* --- M8.0: ITU-T G.994.1 / ISO 3309 HDLC bit-akisi katmani --- */

void ecnt_ghs_hdlc_rx_init(struct ecnt_ghs_hdlc_rx *rx)
{
	if (!rx)
		return;
	memset(rx, 0, sizeof(*rx));
}

int ecnt_ghs_hdlc_rx_push_bit(struct ecnt_ghs_hdlc_rx *rx, u8 bit,
			      struct ecnt_ghs_frame *out_frame)
{
	u8 b = bit ? 1U : 0U;

	if (!rx)
		return -EINVAL;

	if (b) {
		rx->ones_run++;
		/* 7 veya daha fazla ardisik 1: HDLC abort */
		if (rx->ones_run >= 7U) {
			if (rx->in_frame)
				rx->aborts++;
			rx->in_frame = false;
			rx->bit_pos = 0;
			rx->cur_byte = 0;
			rx->len = 0;
			return -EPIPE;
		}
	} else {
		/* 01111110 = HDLC flag (0x7e) */
		if (rx->ones_run == 6U) {
			int rc = 0;

			rx->flags_seen++;
			if (rx->in_frame && rx->len >= 3U) {
				bool fcs_ok = ecnt_ghs_fcs16_verify(rx->buf, rx->len);

				memcpy(rx->last_raw, rx->buf, rx->len);
				rx->last_raw_len = rx->len;
				rx->last_fcs_ok = fcs_ok;
				rx->last_fcs_val = ecnt_ghs_fcs16(rx->buf, rx->len);
				if (fcs_ok)
					rx->fcs_ok_count++;
				if (rx->len >= 7U && out_frame) {
					if (ecnt_ghs_decode_frame(rx->buf, rx->len,
								  out_frame) == 0) {
						rx->frames_ok++;
						rc = 1;
					} else {
						rx->frames_bad_fcs++;
						rc = fcs_ok ? 0 : -EBADMSG;
					}
				} else if (!fcs_ok) {
					rx->frames_bad_fcs++;
				}
			}
			rx->in_frame = true;
			rx->ones_run = 0;
			rx->bit_pos = 0;
			rx->cur_byte = 0;
			rx->len = 0;
			return rc;
		}
		/* 5 ardisik 1 sonrasi gelen 0: bit-unstuffing (at) */
		if (rx->ones_run == 5U) {
			rx->ones_run = 0;
			return 0;
		}
		rx->ones_run = 0;
	}

	if (!rx->in_frame)
		return 0;

	/* LSB-first bayt birlestirme */
	if (b)
		rx->cur_byte |= (u8)(1U << rx->bit_pos);
	rx->bit_pos++;
	if (rx->bit_pos == 8U) {
		if (rx->len >= GHS_OCTET_MAX_BYTES) {
			rx->in_frame = false;
			rx->len = 0;
			rx->bit_pos = 0;
			rx->cur_byte = 0;
			return -EMSGSIZE;
		}
		rx->buf[rx->len++] = rx->cur_byte;
		rx->cur_byte = 0;
		rx->bit_pos = 0;
	}
	return 0;
}

static int hdlc_emit_bit(u8 *out, size_t cap, size_t *pos, u8 bit)
{
	if (*pos >= cap)
		return -ENOSPC;
	out[(*pos)++] = bit ? 1U : 0U;
	return 0;
}

static int hdlc_emit_flag(u8 *out, size_t cap, size_t *pos)
{
	int i, rc;

	for (i = 0; i < 8; i++) {
		rc = hdlc_emit_bit(out, cap, pos, (GHS_HDLC_FLAG >> i) & 1U);
		if (rc)
			return rc;
	}
	return 0;
}

int ecnt_ghs_hdlc_encode_bits(const u8 *raw, size_t raw_len, u8 *bits_out,
			      size_t bits_cap, size_t *bits_len)
{
	size_t pos = 0, i;
	u8 ones = 0;
	int b, rc;

	if (!raw || !bits_out || !bits_len)
		return -EINVAL;

	rc = hdlc_emit_flag(bits_out, bits_cap, &pos);
	if (rc)
		return rc;

	for (i = 0; i < raw_len; i++) {
		for (b = 0; b < 8; b++) {
			u8 bit = (raw[i] >> b) & 1U;

			rc = hdlc_emit_bit(bits_out, bits_cap, &pos, bit);
			if (rc)
				return rc;
			if (bit) {
				ones++;
				if (ones == 5U) {
					rc = hdlc_emit_bit(bits_out, bits_cap, &pos, 0U);
					if (rc)
						return rc;
					ones = 0;
				}
			} else {
				ones = 0;
			}
		}
	}

	rc = hdlc_emit_flag(bits_out, bits_cap, &pos);
	if (rc)
		return rc;
	*bits_len = pos;
	return 0;
}

/*
 * M24: Gercek ITU-T G.994.1 Section 8.1 octet-oriented (byte-stuffed) HDLC
 * alici/verici ve stok tc3162_dmt.ko GhsDpskRx birebir kenar+bayt hizalayici.
 */

void ecnt_ghs_octet_hdlc_rx_init(struct ecnt_ghs_octet_hdlc_rx *rx)
{
	if (!rx)
		return;
	memset(rx, 0, sizeof(*rx));
}

int ecnt_ghs_octet_hdlc_rx_push(struct ecnt_ghs_octet_hdlc_rx *rx, u8 octet)
{
	if (!rx)
		return -EINVAL;

	if (octet == GHS_HDLC_FLAG) {
		int rc = 0;

		rx->flags_seen++;
		if (rx->in_frame && rx->len >= 3U) {
			bool fcs_ok = ecnt_ghs_fcs16_verify(rx->buf, rx->len);

			memcpy(rx->last_raw, rx->buf, rx->len);
			rx->last_raw_len = rx->len;
			rx->last_fcs_ok = fcs_ok;
			rx->last_fcs_val = ecnt_ghs_fcs16(rx->buf, rx->len);
			if (fcs_ok) {
				if (rx->fcs_ok_count == 0U) {
					memcpy(rx->first_ok_raw, rx->buf, rx->len);
					rx->first_ok_len = rx->len;
				}
				if (rx->ok_count < GHS_OCTET_MAX_OK_FRAMES) {
					memcpy(rx->ok_frames[rx->ok_count], rx->buf, rx->len);
					rx->ok_lens[rx->ok_count] = rx->len;
					rx->ok_count++;
				}
				rx->fcs_ok_count++;
				rc = 1;
			} else {
				rx->frames_bad_fcs++;
				rc = -EBADMSG;
			}
		}
		rx->in_frame = true;
		rx->esc = false;
		rx->len = 0;
		return rc;
	}

	if (!rx->in_frame) {
		if (octet == GHS_GALF_OCTET)
			rx->galf_seen++;
		return 0;
	}

	if (octet == GHS_HDLC_ESC) {
		rx->esc = true;
		return 0;
	}

	if (rx->esc) {
		octet ^= GHS_HDLC_ESC_XOR;
		rx->esc = false;
	}

	if (rx->len >= GHS_HDLC_MAX_BYTES) {
		rx->in_frame = false;
		rx->esc = false;
		rx->len = 0;
		return -EMSGSIZE;
	}
	rx->buf[rx->len++] = octet;
	return 0;
}

int ecnt_ghs_octet_hdlc_encode(const u8 *raw, size_t raw_len, u8 *out,
			       size_t out_cap, size_t *out_len)
{
	size_t pos = 0, i;

	if (!raw || !out || !out_len)
		return -EINVAL;
	if (pos >= out_cap)
		return -ENOSPC;
	out[pos++] = GHS_HDLC_FLAG;

	for (i = 0; i < raw_len; i++) {
		u8 b = raw[i];

		if (b == GHS_HDLC_FLAG || b == GHS_HDLC_ESC) {
			if (pos + 2U > out_cap)
				return -ENOSPC;
			out[pos++] = GHS_HDLC_ESC;
			out[pos++] = (u8)(b ^ GHS_HDLC_ESC_XOR);
		} else {
			if (pos + 1U > out_cap)
				return -ENOSPC;
			out[pos++] = b;
		}
	}

	if (pos >= out_cap)
		return -ENOSPC;
	out[pos++] = GHS_HDLC_FLAG;
	*out_len = pos;
	return 0;
}

void ecnt_ghs_stock_dpsk_rx_init(struct ecnt_ghs_stock_dpsk_rx *rx, u8 sync_byte)
{
	if (!rx)
		return;
	memset(rx, 0, sizeof(*rx));
	rx->cnt = 127U;     /* GhsDpskReset: data[113] = 127 */
	rx->bit_win = 0x55U;/* GhsDpskReset: bss[0x57d1] = 85 */
	rx->sync_byte = sync_byte;
}

bool ecnt_ghs_stock_dpsk_rx_push(struct ecnt_ghs_stock_dpsk_rx *rx,
				 u8 dpsk_raw, u8 mode, u8 *out_byte)
{
	u8 sym3, bit, next_cnt, ones = 0, i;

	if (!rx)
		return false;

	sym3 = (mode == 1U) ? (dpsk_raw & 0x07U) : ((dpsk_raw >> 3) & 0x07U);
	bit = (sym3 == 3U || sym3 >= 5U) ? 1U : 0U;

	/* Stok GhsDpskRx+0x80..0x2cc: kenar arama (0xf8 -> 0xfc, cnt=6) */
	if (rx->cnt == 127U) {
		if (bit) {
			if (rx->bit_win == 0xf8U) {
				rx->bit_win = 0xfcU;
				rx->byte_reg = 0U;
				rx->cnt = 6U;
				rx->byte_synced = 0U;
				rx->edges_locked++;
				return false;
			}
			rx->bit_win = (u8)((rx->bit_win >> 1) | 0x80U);
		} else {
			rx->bit_win >>= 1;
		}
		rx->byte_synced = 0U;
		return false;
	}

	rx->bit_win = (u8)((rx->bit_win >> 1) | (bit ? 0x80U : 0U));
	next_cnt = (u8)((rx->cnt + 1U) & 0x3fU);
	rx->cnt = next_cnt;

	if ((next_cnt & 0x07U) != 0U)
		return false;

	for (i = 0; i < 8U; i++) {
		if (rx->bit_win & (1U << i))
			ones++;
	}
	rx->byte_reg = (u8)((rx->byte_reg >> 1) | ((ones >= 6U) ? 0x80U : 0U));

	if (!rx->byte_synced) {
		if (rx->byte_reg == rx->sync_byte) {
			rx->byte_synced = 1U;
			rx->cnt = 0U;
			rx->bytes_out++;
			if (out_byte)
				*out_byte = rx->byte_reg;
			return true;
		}
		return false;
	}

	if (next_cnt == 0U) {
		rx->bytes_out++;
		if (out_byte)
			*out_byte = rx->byte_reg;
		return true;
	}
	return false;
}

/*
 * M28: Standart ITU-T G.994.1 wire-format CLR / MS / ACK(2) olusturucu ve
 * CL / ACK / NAK ayristirici (clean-room).
 */
int ecnt_ghs_build_itu_wire(const u8 *body, size_t body_len, u8 extra_flags,
			    u8 *out, size_t out_cap, size_t *out_len)
{
	u8 raw[GHS_OCTET_MAX_BYTES];
	u16 fcs;
	size_t wlen = 0, i;
	int rc;

	if (!body || !out || !out_len || body_len == 0U ||
	    body_len + 2U > sizeof(raw))
		return -EINVAL;

	memcpy(raw, body, body_len);
	fcs = ecnt_ghs_fcs16(body, body_len);
	raw[body_len] = (u8)(fcs & 0xffU);
	raw[body_len + 1U] = (u8)((fcs >> 8) & 0xffU);

	rc = ecnt_ghs_octet_hdlc_encode(raw, body_len + 2U, out, out_cap, &wlen);
	if (rc)
		return rc;

	if (wlen + extra_flags > out_cap)
		return -ENOSPC;
	for (i = 0; i < extra_flags; i++)
		out[wlen++] = GHS_HDLC_FLAG;
	*out_len = wlen;
	return 0;
}

int ecnt_ghs_build_itu_clr_vdsl2(u8 *out, size_t out_cap, size_t *out_len)
{
	/*
	 * Standart ITU-T G.994.1 CLR (0x03, Rev 2):
	 *   - Identification: T.35 0xb5 0x00 "OPEN" 0x00 0x01, NPar(1)=0x80 (NS yok), SPar(1)=0x80
	 *   - Standard Info:  NPar(1)=0x84, SPar(1)=G.993.2 VDSL2 (oct5 bit5 = 0xa0)
	 *   - G.993.2:        NPar(2)=0x72, SPar(2)=0x11 0x43, Profiles=8a..12b+17a (0x3f 0x41),
	 *                     Annex B/US0 (0x4d), US0 PSD (0x3f 0x0f 0x00 0x00 0x43), PTM (0x07 0xc3)
	 */
	static const u8 clr_body[31] = {
		GHS_ITU_MSG_CLR, 0x02U,
		0xb5U, 0x00U, 'O', 'P', 'E', 'N', 0x00U, 0x01U,
		0x80U, 0x80U,
		0x84U,
		0x00U, 0x00U, 0x00U, 0x00U, 0xa0U,
		0x72U,
		0x11U, 0x43U,
		0x3fU, 0x41U,
		0x4dU,
		0x3fU, 0x0fU, 0x00U, 0x00U, 0x43U,
		0x07U, 0xc3U,
	};

	return ecnt_ghs_build_itu_wire(clr_body, sizeof(clr_body), 2U,
				       out, out_cap, out_len);
}

int ecnt_ghs_build_itu_ms_vdsl2_17a(u8 *out, size_t out_cap, size_t *out_len)
{
	/*
	 * Standart ITU-T G.994.1 MS (0x00, Rev 2, Vendor ID yok):
	 *   G.993.2 VDSL2, Profile 17a (0x00 0x41), Annex B + PTM-TC.
	 */
	static const u8 ms_body[23] = {
		GHS_ITU_MSG_MS, 0x02U,
		0x80U, 0x80U,
		0x80U,
		0x00U, 0x00U, 0x00U, 0x00U, 0xa0U,
		0x72U,
		0x11U, 0x43U,
		0x00U, 0x41U,
		0x44U,
		0x01U, 0x00U, 0x00U, 0x00U, 0x40U,
		0x01U, 0xc0U,
	};

	return ecnt_ghs_build_itu_wire(ms_body, sizeof(ms_body), 2U,
				       out, out_cap, out_len);
}

int ecnt_ghs_build_itu_mr(u8 rev, u8 *out, size_t out_cap, size_t *out_len)
{
	u8 mr_body[2];

	mr_body[0] = GHS_ITU_MSG_MR;
	mr_body[1] = rev;
	return ecnt_ghs_build_itu_wire(mr_body, sizeof(mr_body), 2U,
				       out, out_cap, out_len);
}

int ecnt_ghs_build_itu_ack1(u8 rev, u8 *out, size_t out_cap, size_t *out_len)
{
	u8 ack1_body[2];

	ack1_body[0] = GHS_ITU_MSG_ACK1;
	ack1_body[1] = rev;
	return ecnt_ghs_build_itu_wire(ack1_body, sizeof(ack1_body), 2U,
				       out, out_cap, out_len);
}

int ecnt_ghs_build_itu_ack2(u8 *out, size_t out_cap, size_t *out_len)
{
	static const u8 ack2_body[2] = { GHS_ITU_MSG_ACK2, 0x02U };

	return ecnt_ghs_build_itu_wire(ack2_body, sizeof(ack2_body), 1U,
				       out, out_cap, out_len);
}

const char *ecnt_ghs_itu_msg_name(u8 msg_code)
{
	switch (msg_code) {
	case GHS_ITU_MSG_MS:		return "MS";
	case GHS_ITU_MSG_MR:		return "MR";
	case GHS_ITU_MSG_CL:		return "CL";
	case GHS_ITU_MSG_CLR:		return "CLR";
	case GHS_ITU_MSG_MP:		return "MP";
	case GHS_ITU_MSG_ACK1:		return "ACK(1)";
	case GHS_ITU_MSG_ACK2:		return "ACK(2)";
	case GHS_ITU_MSG_NAK_CD:	return "NAK-CD";
	case GHS_ITU_MSG_NAK_EF:	return "NAK-EF";
	case GHS_ITU_MSG_NAK_NR:	return "NAK-NR";
	case GHS_ITU_MSG_NAK_NS:	return "NAK-NS";
	case GHS_ITU_MSG_REQ_MS:	return "REQ-MS";
	case GHS_ITU_MSG_REQ_MR:	return "REQ-MR";
	case GHS_ITU_MSG_REQ_CLR:	return "REQ-CLR";
	case GHS_ITU_MSG_REQ_RTX:	return "REQ-RTX";
	default:
		if ((msg_code & 0x0fU) == GHS_ITU_MSG_CL)
			return "CL-SEG";
		if ((msg_code & 0x0fU) == GHS_ITU_MSG_CLR)
			return "CLR-SEG";
		return "OTHER";
	}
}

int ecnt_ghs_parse_itu_frame(const u8 *raw_with_fcs, size_t total_len,
			     struct ecnt_ghs_itu_info *info)
{
	size_t body_len, idx, oct_idx;

	if (!raw_with_fcs || !info || total_len < 4U)
		return -EINVAL;
	if (!ecnt_ghs_fcs16_verify(raw_with_fcs, total_len))
		return -EBADMSG;

	memset(info, 0, sizeof(*info));
	body_len = total_len - 2U;
	info->msg_code = raw_with_fcs[0];
	info->revision = raw_with_fcs[1];
	info->is_cl_final = (info->msg_code == GHS_ITU_MSG_CL);
	info->is_cl_partial = ((info->msg_code & 0x0fU) == GHS_ITU_MSG_CL &&
			       info->msg_code != GHS_ITU_MSG_CL);
	info->is_ack1 = (info->msg_code == GHS_ITU_MSG_ACK1);
	info->is_ack2 = (info->msg_code == GHS_ITU_MSG_ACK2);

	if (((info->is_cl_final || info->msg_code == GHS_ITU_MSG_CLR) &&
	     body_len >= 12U) ||
	    (info->msg_code == GHS_ITU_MSG_MS && body_len >= 10U)) {
		if (info->is_cl_final || info->msg_code == GHS_ITU_MSG_CLR) {
			info->has_vendor = true;
			memcpy(info->vendor_id, &raw_with_fcs[2], 8U);
			idx = 10U;
		} else {
			idx = 2U;
		}

		/* I-field NPar(1) + SPar(1) atla, S-field NPar(1) atla, SPar(1) tara */
		while (idx < body_len && !(raw_with_fcs[idx] & 0x80U))
			idx++;
		idx++; /* I-field NPar(1) sonu */
		while (idx < body_len && !(raw_with_fcs[idx] & 0x80U))
			idx++;
		idx++; /* I-field SPar(1) sonu */
		while (idx < body_len && !(raw_with_fcs[idx] & 0x80U))
			idx++;
		idx++; /* S-field NPar(1) sonu */

		oct_idx = 0U;
		while (idx < body_len && oct_idx < 6U) {
			u8 b = raw_with_fcs[idx++];

			if (oct_idx == 4U && (b & 0x20U))
				info->has_vdsl2 = true;
			oct_idx++;
			if (b & 0x80U)
				break;
		}
	}
	return 0;
}
