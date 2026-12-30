/* SPDX-License-Identifier: GPL-2.0 */
/*
 * econet_dmt_vdsl2.h - Standart ITU-T G.993.2 (VDSL2 Profil 17a) cekirdek katmani
 *
 * Clean-room uygulama: yalnizca tam sayi (integer-only) aritmetik kullanir,
 * Linux cekirdek FPU/soft-float kurallarina %100 uygundur.
 */
#ifndef _ECONET_DMT_VDSL2_H_
#define _ECONET_DMT_VDSL2_H_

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
typedef int16_t s16;
#endif

/* ITU-T G.993.2 Profil 17a temel sabitleri */
#define VDSL2_17A_MAX_TONES		4096U
#define VDSL2_17A_TONE_SPACING_HZ	4312U /* 4.3125 kHz (yaklasik tam sayi) */
#define VDSL2_17A_SYMBOL_RATE_HZ	4000U /* 250 us sembol suresi */
#define VDSL2_17A_MIN_BITS_PER_TONE	2U
#define VDSL2_17A_MAX_BITS_PER_TONE	15U
#define VDSL2_17A_DEFAULT_GAP_TENTH_DB	98U   /* ~9.8 dB Shannon coding gap (ornek) */
#define VDSL2_17A_STEP_TENTH_DB		30U   /* 3.0 dB / bit */
#define VDSL2_17A_LIVE_PILOT_TONE	502U  /* Ana modem Showtime olcumu (0x0a2c) */
#define VDSL2_17A_LIVE_US1_START	871U  /* Ana modem Showtime olcumu (0x0e00) */
#define VDSL2_17A_LIVE_US1_END		1205U
#define VDSL2_17A_LIVE_US2_START	1972U /* Ana modem Showtime olcumu (0x0e04) */
#define VDSL2_17A_LIVE_US2_END		2782U

enum ecnt_vdsl2_dir {
	VDSL2_DIR_NONE = 0,
	VDSL2_DIR_US,
	VDSL2_DIR_DS,
};

enum ecnt_vdsl2_state {
	VDSL2_ST_IDLE = 0,
	VDSL2_ST_QUIET1,
	VDSL2_ST_CH_DISCOVERY,
	VDSL2_ST_TRAINING1,
	VDSL2_ST_TRAINING2,
	VDSL2_ST_MEDLEY,
	VDSL2_ST_CH_ANALYSIS,
	VDSL2_ST_EXCHANGE,
	VDSL2_ST_SHOWTIME,
	VDSL2_ST_LOSS,
};

enum ecnt_vdsl2_event {
	VDSL2_EV_START = 0,
	VDSL2_EV_SYNC_OK,
	VDSL2_EV_TEQ_READY,
	VDSL2_EV_FEQ_READY,
	VDSL2_EV_MEDLEY_DONE,
	VDSL2_EV_SOC_EXCHANGE_OK,
	VDSL2_EV_LOS,
	VDSL2_EV_RESET,
};

struct ecnt_vdsl2_band {
	enum ecnt_vdsl2_dir dir;
	u16 start_tone;
	u16 end_tone;
};

struct ecnt_vdsl2_rate_est {
	u32 ds_bits_sum;
	u32 us_bits_sum;
	u32 ds_kbps;
	u32 us_kbps;
	u16 ds_active_tones;
	u16 us_active_tones;
};

struct ecnt_vdsl2_ctx {
	enum ecnt_vdsl2_state state;
	u16 profile_id; /* 17 = 17a */
	u16 snr_margin_tenth_db;
	u32 transitions;
	bool ptm_link_ready;
	struct ecnt_vdsl2_rate_est rates;
};

enum ecnt_vdsl2_dir ecnt_vdsl2_17a_tone_dir(u16 tone_idx);
u8 ecnt_vdsl2_snr_to_bits(s16 snr_tenth_db, u16 gap_tenth_db, u16 margin_tenth_db);
void ecnt_vdsl2_calc_rate_17a(const s16 *tone_snr_tenth_db, u16 tone_count,
			      u16 margin_tenth_db,
			      struct ecnt_vdsl2_rate_est *out);
void ecnt_vdsl2_init(struct ecnt_vdsl2_ctx *ctx, u16 margin_tenth_db);
int ecnt_vdsl2_fsm_step(struct ecnt_vdsl2_ctx *ctx, enum ecnt_vdsl2_event ev);
const char *ecnt_vdsl2_state_name(enum ecnt_vdsl2_state st);


/* M31: ITU-T G.993.2 Section 12.2.3 SOC HDLC & I/Q guc yardimcilari */
#define VDSL2_SOC_FLAG_OCTET		0x7eU
#define VDSL2_SOC_ESC_OCTET		0x7dU
#define VDSL2_SOC_IDLE_OCTET		0x81U
#define VDSL2_SOC_MAX_FRAME_BYTES	1024U
#define VDSL2_SOC_MAX_OK_FRAMES		4U

#define VDSL2_SOC_MSG_O_SIGNATURE	0x01U
#define VDSL2_SOC_MSG_O_UPDATE		0x02U
#define VDSL2_SOC_MSG_O_MSG1		0x03U
#define VDSL2_SOC_MSG_O_TPS		0x04U
#define VDSL2_SOC_MSG_O_PMS		0x05U
#define VDSL2_SOC_MSG_O_PMD		0x06U
#define VDSL2_SOC_MSG_R_MSG1		0x81U
#define VDSL2_SOC_MSG_R_UPDATE		0x82U
#define VDSL2_SOC_MSG_R_MSG2		0x83U
#define VDSL2_SOC_MSG_R_PMS		0x84U
#define VDSL2_SOC_MSG_R_PMD		0x85U

struct ecnt_vdsl2_soc_rx {
	bool in_frame;
	bool esc_next;
	u8 cur[VDSL2_SOC_MAX_FRAME_BYTES];
	size_t cur_len;
	u32 flags_seen;
	u32 idle_seen;
	u32 fcs_ok_count;
	u32 bad_fcs_count;
	u8 ok_frames[VDSL2_SOC_MAX_OK_FRAMES][VDSL2_SOC_MAX_FRAME_BYTES];
	size_t ok_lens[VDSL2_SOC_MAX_OK_FRAMES];
	u8 ok_count;
};

u32 ecnt_vdsl2_iq_pwr(u32 iq_packed);
u8 ecnt_vdsl2_soc_vote4(const u8 b[4], bool *valid);
u16 ecnt_vdsl2_soc_fcs16(const u8 *data, size_t len);
bool ecnt_vdsl2_soc_fcs16_verify(const u8 *frame_with_fcs, size_t total_len);
void ecnt_vdsl2_soc_rx_init(struct ecnt_vdsl2_soc_rx *rx);
int ecnt_vdsl2_soc_rx_push(struct ecnt_vdsl2_soc_rx *rx, u8 octet);
const char *ecnt_vdsl2_soc_msg_name(u8 msg_id);

/* M35: VDSL2 17a TX Discovery 1 / SOC HDLC ureticileri */
#define VDSL2_SYMGEN_ST_QUIET		0U
#define VDSL2_SYMGEN_ST_SOC_DATA	15U
#define VDSL2_SYMGEN_ST_SYNCHRO_B	19U
#define VDSL2_SYMGEN_ST_SYNCHRO_A	20U
#define VDSL2_SYMGEN_ST_CD1_IDLE	21U
#define VDSL2_SYMGEN_ST_QUIET_EXIT	31U

u16 ecnt_vdsl2_qam_gain_to_exp(u16 linear_gain);
u32 ecnt_vdsl2_symgen_cmd(u8 state_type, u16 sym_len, bool toggle_cp,
			  bool toggle_ta, u8 flags_29_30, bool toggle_pg);
struct ecnt_vdsl2_psd_bp {
	u16 tone;
	u16 psd;
};

struct ecnt_vdsl2_upbo_band {
	u16 a_raw;
	u16 b_raw;
};

struct ecnt_vdsl2_osig_info {
	bool valid;
	u8 rev;
	u8 n_ds_bands;
	u16 ds_band_start[5];
	u16 ds_band_stop[5];
	u8 n_us_bands;
	u16 us_band_start[5];
	u16 us_band_stop[5];
	u8 n_us_psd_bp;
	struct ecnt_vdsl2_psd_bp us_psd_bp[32];
	u16 max_nom_psd_ds;
	u16 max_nom_atp_us;
	u8 n_upbo;
	struct ecnt_vdsl2_upbo_band upbo[4];
	u16 kl0_ref[4];
};

int ecnt_vdsl2_parse_o_signature(const u8 *frame, size_t len,
				 struct ecnt_vdsl2_osig_info *out);
size_t ecnt_vdsl2_soc_hdlc_encode_raw(const u8 *body, size_t body_len,
				      u8 *out, size_t out_cap);
size_t ecnt_vdsl2_soc_hdlc_encode(const u8 *body, size_t body_len,
				  u8 *out, size_t out_cap);
size_t ecnt_vdsl2_build_r_msg1_from_osig(const struct ecnt_vdsl2_osig_info *osig,
					 u16 kl0_tenth_db, u16 max_psd_desc,
					 bool upbo_enable, u8 tx_win_param,
					 u16 cp_len, u8 *out, size_t out_cap);
size_t ecnt_vdsl2_build_r_msg1_body(u16 kl0_tenth_db, u16 max_psd_desc,
				    u8 tx_win_param, u16 cp_len,
				    u8 *out, size_t out_cap);

#endif /* _ECONET_DMT_VDSL2_H_ */
