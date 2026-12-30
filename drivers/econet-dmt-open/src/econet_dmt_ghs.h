/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_ghs.h - Standart ITU-T G.994.1 (G.hs) el sikisma protokol katmani
 *
 * Clean-room uygulama: yalnizca ITU-T G.994.1 kamuya acik spesifikasyonuna
 * dayanir. Hem Linux cekirdek modulu hem de host birim testi olarak derlenir.
 */
#ifndef _ECONET_DMT_GHS_H_
#define _ECONET_DMT_GHS_H_

#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/stddef.h>
#else
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
#endif

/* ITU-T G.994.1 mesaj tipleri (Tablo 7 / G.994.1) */
#define GHS_MSG_CL		0x00U
#define GHS_MSG_CLR		0x01U
#define GHS_MSG_MS		0x02U
#define GHS_MSG_MR		0x03U
#define GHS_MSG_REQ_MS		0x42U
#define GHS_MSG_REQ_MR		0x43U
#define GHS_MSG_REQ_CLR		0x41U
#define GHS_MSG_ACK1		0x81U
#define GHS_MSG_ACK2		0x82U
#define GHS_MSG_NAK_EF		0x91U
#define GHS_MSG_NAK_NR		0x92U
#define GHS_MSG_NAK_NS		0x93U
#define GHS_MSG_NAK_CD		0x94U

/* ITU-T G.994.1 revizyon ve bayrak bitleri */
#define GHS_STD_ID_REVISION	0x01U
#define GHS_CAP_VDSL2		(1U << 0) /* G.993.2 */
#define GHS_CAP_ADSL2PLUS	(1U << 1) /* G.992.5 */
#define GHS_CAP_GINP		(1U << 2) /* G.998.4 */

/* HDLC / G.994.1 FCS sabitleri (CRC-16-CCITT reflected 0x8408) */
#define GHS_FCS_INIT		0xffffU
#define GHS_FCS_GOOD		0xf0b8U
#define GHS_MAX_FRAME_LEN	64

enum ecnt_ghs_state {
	GHS_STATE_IDLE = 0,
	GHS_STATE_R_TONES_REQ,
	GHS_STATE_C_TONES_WAIT,
	GHS_STATE_RX_CL,
	GHS_STATE_TX_CLR,
	GHS_STATE_RX_MS,
	GHS_STATE_TX_ACK,
	GHS_STATE_HANDOFF_VDSL2,
	GHS_STATE_HANDOFF_ADSL2,
	GHS_STATE_FAILED,
};

enum ecnt_ghs_event {
	GHS_EV_START = 0,
	GHS_EV_TONE_TX_DONE,
	GHS_EV_C_TONES_DETECTED,
	GHS_EV_FRAME_RX,
	GHS_EV_TIMEOUT,
	GHS_EV_RESET,
};

struct ecnt_ghs_frame {
	u8 msg_type;
	u8 revision;
	u8 caps;
	u8 country_id;
	u8 payload_len;
	u8 payload[GHS_MAX_FRAME_LEN];
};

struct ecnt_ghs_ctx {
	enum ecnt_ghs_state state;
	u8 local_caps;
	u8 peer_caps;
	u8 selected_mode;
	u8 retries;
	u8 max_retries;
	u8 last_rx_msg;
	u8 last_tx_msg;
	bool tx_pending;
	struct ecnt_ghs_frame tx_frame;
};

/* CRC-16-CCITT (G.994.1 / HDLC FCS) */
u16 ecnt_ghs_fcs16(const u8 *data, size_t len);
bool ecnt_ghs_fcs16_verify(const u8 *frame_with_fcs, size_t total_len);

/* Cerceve kodlama ve cozumleme (FCS dahil ham bayt dizisi) */
int ecnt_ghs_encode_frame(const struct ecnt_ghs_frame *f, u8 *out,
			  size_t out_cap, size_t *out_len);
int ecnt_ghs_decode_frame(const u8 *raw, size_t raw_len,
			  struct ecnt_ghs_frame *out);

/* ITU-T G.994.1 Standart Bilgi Alani (NPar/SPar) bitleri (minimal 17a/2+) */
#define GHS_SPAR1_G993_2_VDSL2		(1U << 0)
#define GHS_SPAR1_G992_5_ADSL2P		(1U << 2)
#define GHS_NPAR2_PROFILE_17A		(1U << 4)
#define GHS_NPAR2_PTM_TC		(1U << 1)

/* Standart G.994.1 NPar/SPar TLV olusturucu ve cozucu */
int ecnt_ghs_build_std_tlv(u8 spar1, u8 npar2, u8 *out, size_t out_cap,
			   size_t *out_len);
int ecnt_ghs_parse_std_tlv(const u8 *in, size_t len, u8 *spar1, u8 *npar2);

/* M8.0: ITU-T G.994.1 / ISO 3309 HDLC (0x7e flag + bit-stuffing) alici/verici */
#define GHS_HDLC_FLAG		0x7eU
#define GHS_HDLC_ESC		0x7dU
#define GHS_HDLC_ESC_XOR	0x20U
#define GHS_GALF_OCTET		0x81U
#define GHS_HDLC_MAX_BYTES	(GHS_MAX_FRAME_LEN + 16U)
#define GHS_OCTET_MAX_BYTES	256U
#define GHS_OCTET_MAX_OK_FRAMES	4U

/* Gercek ITU-T G.994.1 Tablo 7 wire-format mesaj kodlari */
#define GHS_ITU_MSG_MS		0x00U
#define GHS_ITU_MSG_MR		0x01U
#define GHS_ITU_MSG_CL		0x02U
#define GHS_ITU_MSG_CLR		0x03U
#define GHS_ITU_MSG_MP		0x04U
#define GHS_ITU_MSG_ACK1	0x10U
#define GHS_ITU_MSG_ACK2	0x11U
#define GHS_ITU_MSG_NAK_CD	0x20U
#define GHS_ITU_MSG_NAK_EF	0x21U
#define GHS_ITU_MSG_NAK_NR	0x22U
#define GHS_ITU_MSG_NAK_NS	0x23U
#define GHS_ITU_MSG_REQ_MS	0x34U
#define GHS_ITU_MSG_REQ_MR	0x35U
#define GHS_ITU_MSG_REQ_CLR	0x37U
#define GHS_ITU_MSG_REQ_RTX	0x38U

struct ecnt_ghs_hdlc_rx {
	bool in_frame;
	u8 ones_run;
	u8 cur_byte;
	u8 bit_pos;
	u8 buf[GHS_HDLC_MAX_BYTES];
	size_t len;
	u32 flags_seen;
	u32 fcs_ok_count;
	u32 frames_ok;
	u32 frames_bad_fcs;
	u32 aborts;
	u8 last_raw[GHS_HDLC_MAX_BYTES];
	size_t last_raw_len;
	bool last_fcs_ok;
	u16 last_fcs_val;
};

void ecnt_ghs_hdlc_rx_init(struct ecnt_ghs_hdlc_rx *rx);
/* Gecerli bir cerceve cozuldugunde 1, devam ederken 0, hata/abort'ta <0 doner */
int ecnt_ghs_hdlc_rx_push_bit(struct ecnt_ghs_hdlc_rx *rx, u8 bit,
			      struct ecnt_ghs_frame *out_frame);
/* Ham baytlari 0x7e flag + bit-stuffing ile bit dizisine (LSB-first) kodlar */
int ecnt_ghs_hdlc_encode_bits(const u8 *raw, size_t raw_len, u8 *bits_out,
			      size_t bits_cap, size_t *bits_len);

/*
 * M24: Gercek ITU-T G.994.1 Section 8.1 octet-oriented (byte-stuffed: 0x7e flag,
 * 0x7d escape XOR 0x20, FCS=0xf0b8) HDLC alici/verici + stok GhsDpskRx hizalayici.
 */
struct ecnt_ghs_octet_hdlc_rx {
	bool in_frame;
	bool esc;
	u8 buf[GHS_OCTET_MAX_BYTES];
	size_t len;
	u32 galf_seen;
	u32 flags_seen;
	u32 fcs_ok_count;
	u32 frames_bad_fcs;
	u8 last_raw[GHS_OCTET_MAX_BYTES];
	size_t last_raw_len;
	bool last_fcs_ok;
	u16 last_fcs_val;
	u8 first_ok_raw[GHS_OCTET_MAX_BYTES];
	size_t first_ok_len;
	u8 ok_frames[GHS_OCTET_MAX_OK_FRAMES][GHS_OCTET_MAX_BYTES];
	size_t ok_lens[GHS_OCTET_MAX_OK_FRAMES];
	u8 ok_count;
};

struct ecnt_ghs_itu_info {
	u8 msg_code;
	u8 revision;
	bool has_vendor;
	u8 vendor_id[8];
	bool is_cl_final;
	bool is_cl_partial;
	bool is_ack1;
	bool is_ack2;
	bool has_vdsl2;
};

struct ecnt_ghs_stock_dpsk_rx {
	u8 cnt;         /* 127 = kenar arama (0xf8), 0..63 = 64 sembol / bayt */
	u8 bit_win;     /* 8-sembol kaydirma penceresi (ones >= 6 -> 1) */
	u8 byte_reg;    /* LSB-first 8-bit bayt biriktirici */
	u8 byte_synced; /* 0 = sync_byte araniyor, 1 = bayt hizali */
	u8 sync_byte;   /* 0x81 (C-GALF1) veya 0x7e (C-FLAG1) */
	u32 edges_locked;
	u32 bytes_out;
};

void ecnt_ghs_octet_hdlc_rx_init(struct ecnt_ghs_octet_hdlc_rx *rx);
/* Gecerli FCS-16 cercevesinde 1, devam ederken 0, bozuk FCS'de -EBADMSG doner */
int ecnt_ghs_octet_hdlc_rx_push(struct ecnt_ghs_octet_hdlc_rx *rx, u8 octet);
/* Ham baytlari 0x7e + 0x7d^0x20 byte-stuffing ile kodlar */
int ecnt_ghs_octet_hdlc_encode(const u8 *raw, size_t raw_len, u8 *out,
			       size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_wire(const u8 *body, size_t body_len, u8 extra_flags,
			    u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_clr_vdsl2(u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_ms_vdsl2_17a(u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_mr(u8 rev, u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_ack1(u8 rev, u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_build_itu_ack2(u8 *out, size_t out_cap, size_t *out_len);
int ecnt_ghs_parse_itu_frame(const u8 *raw_with_fcs, size_t total_len,
			     struct ecnt_ghs_itu_info *info);
const char *ecnt_ghs_itu_msg_name(u8 msg_code);

void ecnt_ghs_stock_dpsk_rx_init(struct ecnt_ghs_stock_dpsk_rx *rx, u8 sync_byte);
/* 1 DMT sembol ornegi (IntPeriod=0) besler; tam bayt olusunca true doner */
bool ecnt_ghs_stock_dpsk_rx_push(struct ecnt_ghs_stock_dpsk_rx *rx,
				 u8 dpsk_raw, u8 mode, u8 *out_byte);

/* G.994.1 durum makinesi (CPE / RT tarafi) */
void ecnt_ghs_init(struct ecnt_ghs_ctx *ctx, u8 local_caps, u8 max_retries);
int ecnt_ghs_fsm_step(struct ecnt_ghs_ctx *ctx, enum ecnt_ghs_event ev,
		      const struct ecnt_ghs_frame *rx);
const char *ecnt_ghs_state_name(enum ecnt_ghs_state st);

#endif /* _ECONET_DMT_GHS_H_ */
