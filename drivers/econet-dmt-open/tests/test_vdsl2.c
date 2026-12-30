// SPDX-License-Identifier: GPL-2.0
/* Host birim testi: econet_dmt_vdsl2.c (Profil 17a bant plani, bitloading, FSM) */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/econet_dmt_vdsl2.h"

static void test_bandplan_and_bitloading(void)
{
	assert(ecnt_vdsl2_17a_tone_dir(0) == VDSL2_DIR_NONE);
	assert(ecnt_vdsl2_17a_tone_dir(10) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(100) == VDSL2_DIR_DS);
	assert(ecnt_vdsl2_17a_tone_dir(870) == VDSL2_DIR_DS); /* canli US1=871 */
	assert(ecnt_vdsl2_17a_tone_dir(871) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(1000) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(1500) == VDSL2_DIR_DS);
	assert(ecnt_vdsl2_17a_tone_dir(1972) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(2200) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(2782) == VDSL2_DIR_US);
	assert(ecnt_vdsl2_17a_tone_dir(3000) == VDSL2_DIR_DS);

	assert(ecnt_vdsl2_snr_to_bits(150, 98, 60) == 0);  /* -0.8 dB -> 0 bit */
	assert(ecnt_vdsl2_snr_to_bits(220, 98, 60) == 2);  /* 6.2 dB -> 2 bit */
	assert(ecnt_vdsl2_snr_to_bits(700, 98, 60) == 15); /* 54.2 dB -> cap 15 */
	printf("[PASS] 17a bant plani & tamsayi SNR->bitloading\n");
}

static void test_rate_estimate(void)
{
	s16 snr[VDSL2_17A_MAX_TONES];
	struct ecnt_vdsl2_rate_est est;
	size_t i;

	for (i = 0; i < VDSL2_17A_MAX_TONES; i++)
		snr[i] = 400; /* 40.0 dB -> eff=24.2 dB -> 8 bit/ton */

	ecnt_vdsl2_calc_rate_17a(snr, VDSL2_17A_MAX_TONES, 60, &est);
	assert(est.ds_active_tones == (870 - 33 + 1) + (1971 - 1206 + 1) + (4095 - 2783 + 1));
	assert(est.us_active_tones == (32 - 7 + 1) + (1205 - 871 + 1) + (2782 - 1972 + 1));
	assert(est.ds_kbps == est.ds_active_tones * 8U * 4U);
	assert(est.us_kbps == est.us_active_tones * 8U * 4U);
	printf("[PASS] 17a hiz tahmini: DS=%u kbps (%u ton), US=%u kbps (%u ton)\n",
	       est.ds_kbps, est.ds_active_tones, est.us_kbps, est.us_active_tones);
}

static void test_fsm_showtime_and_los(void)
{
	struct ecnt_vdsl2_ctx ctx;

	ecnt_vdsl2_init(&ctx, 60);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_START) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SYNC_OK) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_TEQ_READY) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_FEQ_READY) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_MEDLEY_DONE) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SYNC_OK) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SOC_EXCHANGE_OK) == 0);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_SOC_EXCHANGE_OK) == 0);
	assert(ctx.state == VDSL2_ST_SHOWTIME);
	assert(ctx.ptm_link_ready);

	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_LOS) == 0);
	assert(ctx.state == VDSL2_ST_LOSS);
	assert(!ctx.ptm_link_ready);
	assert(ecnt_vdsl2_fsm_step(&ctx, VDSL2_EV_START) == 0);
	assert(ctx.state == VDSL2_ST_QUIET1);
	printf("[PASS] VDSL2 17a FSM SHOWTIME + LOS kurtarma\n");
}

static void test_iq_pwr_and_soc_hdlc(void)
{
	struct ecnt_vdsl2_soc_rx rx;
	u8 v_ok[4] = { 0x7e, 0x7e, 0x12, 0x7e };
	u8 v_bad[4] = { 0x01, 0x02, 0x03, 0x04 };
	bool valid = false;
	/* Sentetik O-SIGNATURE (msg=0x01) + escape iceren 0x7e/0x7d testi */
	u8 body[6] = { VDSL2_SOC_MSG_O_SIGNATURE, 0x00, 0x7e, 0x7d, 0x11, 0x22 };
	u16 fcs;
	u8 frame[8];
	size_t i;

	/* I/Q guc: (-602, -602) = 0xfda6fda6 -> 602^2 + 602^2 = 724808 */
	assert(ecnt_vdsl2_iq_pwr(0xfda6fda6U) == 724808U);
	assert(ecnt_vdsl2_iq_pwr(0x0003fffcU) == 25U); /* (3, -4) -> 25 */

	assert(ecnt_vdsl2_soc_vote4(v_ok, &valid) == 0x7e && valid);
	assert(ecnt_vdsl2_soc_vote4(v_bad, &valid) == 0xff && !valid);

	fcs = ecnt_vdsl2_soc_fcs16(body, sizeof(body));
	for (i = 0; i < sizeof(body); i++)
		frame[i] = body[i];
	frame[6] = (u8)(fcs & 0xffU);
	frame[7] = (u8)(fcs >> 8);
	assert(ecnt_vdsl2_soc_fcs16_verify(frame, sizeof(frame)));

	ecnt_vdsl2_soc_rx_init(&rx);
	ecnt_vdsl2_soc_rx_push(&rx, VDSL2_SOC_IDLE_OCTET);
	ecnt_vdsl2_soc_rx_push(&rx, VDSL2_SOC_FLAG_OCTET);
	for (i = 0; i < sizeof(frame); i++) {
		if (frame[i] == 0x7e || frame[i] == 0x7d) {
			ecnt_vdsl2_soc_rx_push(&rx, 0x7d);
			ecnt_vdsl2_soc_rx_push(&rx, (u8)(frame[i] ^ 0x20U));
		} else {
			ecnt_vdsl2_soc_rx_push(&rx, frame[i]);
		}
	}
	assert(ecnt_vdsl2_soc_rx_push(&rx, VDSL2_SOC_FLAG_OCTET) == 1);
	assert(rx.fcs_ok_count == 1U && rx.bad_fcs_count == 0U && rx.idle_seen == 1U);
	assert(rx.ok_count == 1U && rx.ok_lens[0] == sizeof(frame));
	assert(rx.ok_frames[0][0] == VDSL2_SOC_MSG_O_SIGNATURE);
	printf("[PASS] M31 I/Q guc + SOC cogunluk oylamasi + HDLC/FCS-16 O-SIGNATURE\n");
}

static void test_m35_tx_helpers(void)
{
	u8 body[64], hdlc[128];
	size_t blen, hlen, i;
	struct ecnt_vdsl2_soc_rx rx;
	u32 cmd;

	/* Stok Vdsl2QamGainTransToExpFormat() dogrulamasi */
	assert(ecnt_vdsl2_qam_gain_to_exp(0U) == 0U);
	assert(ecnt_vdsl2_qam_gain_to_exp(511U) == 511U);
	assert(ecnt_vdsl2_qam_gain_to_exp(512U) == 0x0300U);   /* exp=1, mant=256 */
	assert(ecnt_vdsl2_qam_gain_to_exp(8192U) == 0x0b00U);  /* exp=5, mant=256 */

	/* Stok HwSymGenVdsl2Signal(21, 2048, 1, 1, 0, 1) */
	cmd = ecnt_vdsl2_symgen_cmd(VDSL2_SYMGEN_ST_CD1_IDLE, 2048U, true, true, 0U, true);
	assert((cmd & 0x3fU) == 21U);
	assert(((cmd >> 6) & 0xffffU) == 2048U);
	assert((cmd & 0x00800000U) != 0U);
	assert((cmd & (1U << 22)) != 0U);
	assert((cmd & (1U << 24)) != 0U);
	assert((cmd & (1U << 31)) != 0U);

	/* R-MSG1 (0x81) + HDLC encode -> decode round-trip (rev < 5 -> 63B) */
	blen = ecnt_vdsl2_build_r_msg1_body(0x0064U, 495U, 0xe0U, 320U, body, sizeof(body));
	assert(blen == 63U && body[2] == VDSL2_SOC_MSG_R_MSG1);
	hlen = ecnt_vdsl2_soc_hdlc_encode(body, blen, hdlc, sizeof(hdlc));
	assert(hlen >= blen + 4U && hdlc[0] == 0x7eU && hdlc[hlen - 1U] == 0x7eU);

	ecnt_vdsl2_soc_rx_init(&rx);
	for (i = 0U; i < hlen; i++)
		ecnt_vdsl2_soc_rx_push(&rx, hdlc[i]);
	assert(rx.fcs_ok_count == 1U && rx.bad_fcs_count == 0U);
	assert(rx.ok_count == 1U && rx.ok_lens[0] == blen + 2U);
	assert(rx.ok_frames[0][2] == VDSL2_SOC_MSG_R_MSG1);
	printf("[PASS] M35 QAM gain->exp + SymGen VDSL2 cmd + R-MSG1 HDLC round-trip\n");
}

static void test_a3_osig_and_r_msg1_exact(void)
{
	/* atlas/m35r_vdsl2_ucalc60_2.txt satir 28..40: canli 195B O-SIGNATURE (193B + 2B FCS) */
	static const u8 live_osig[195] = {
		0x01, 0x11, 0x01, 0x03, 0x35, 0xb0, 0x21, 0x7a,
		0x94, 0xc0, 0xf7, 0x7a, 0xe9, 0x03, 0x02, 0x00,
		0x07, 0x4b, 0x53, 0x67, 0xad, 0xe7, 0xb4, 0x14,
		0x1b, 0x30, 0x01, 0x1b, 0x30, 0x20, 0x35, 0x70,
		0x21, 0x40, 0xb0, 0x41, 0x40, 0xb1, 0x00, 0x3a,
		0x71, 0x78, 0x39, 0x82, 0x00, 0x37, 0xc3, 0x33,
		0x34, 0x93, 0x5b, 0x1b, 0x33, 0x5c, 0x1b, 0x34,
		0xbf, 0x35, 0x34, 0xc0, 0x36, 0x84, 0xdd, 0x35,
		0x47, 0xa9, 0x1b, 0x37, 0xaa, 0x1b, 0x3a, 0xe8,
		0x34, 0x3a, 0xe9, 0x34, 0x3f, 0x77, 0x1b, 0x3f,
		0x78, 0x1b, 0x3f, 0xff, 0x0f, 0x1b, 0x30, 0x01,
		0x1b, 0x30, 0x06, 0x3a, 0x70, 0x07, 0x3a, 0x70,
		0x20, 0x1b, 0x30, 0x21, 0x1b, 0x33, 0x66, 0x37,
		0x83, 0x67, 0x36, 0x94, 0xb5, 0x1b, 0x34, 0xb6,
		0x1b, 0x37, 0xb3, 0x35, 0x47, 0xb4, 0x34, 0xd9,
		0x0f, 0x34, 0xda, 0xde, 0x1b, 0x3a, 0xdf, 0x1b,
		0x3f, 0xff, 0x0a, 0x33, 0x40, 0x21, 0x36, 0xa0,
		0x2b, 0x36, 0xa2, 0x77, 0x35, 0x93, 0x33, 0x32,
		0x63, 0x5b, 0x33, 0x04, 0xc0, 0x34, 0x54, 0xdd,
		0x33, 0x17, 0xa9, 0x32, 0x0a, 0xe9, 0x32, 0x0f,
		0x77, 0x01, 0xeb, 0x00, 0x91, 0x02, 0x3f, 0xc6,
		0x72, 0x26, 0x76, 0x72, 0x32, 0x00, 0x01, 0x36,
		0x00, 0x50, 0x80, 0x01, 0x00, 0x01, 0x0a, 0x00,
		0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x27, 0xcc
	};
	static const u8 exp_upbo1_kl0_0[45] = {
		0x19, 0x00, 0x01, 0x19, 0x00, 0x06, 0x36, 0x60, 0x07,
		0x36, 0x60, 0x20, 0x19, 0x00, 0x21, 0x19, 0x03, 0x66,
		0x2a, 0x03, 0x67, 0x28, 0x34, 0xb5, 0x19, 0x04, 0xb6,
		0x19, 0x07, 0xb3, 0x2c, 0x47, 0xb4, 0x2b, 0x99, 0x0f,
		0x2a, 0xca, 0xde, 0x19, 0x0a, 0xdf, 0x19, 0x0f, 0xff
	};
	static const u8 exp_upbo1_kl0_100[45] = {
		0x19, 0x00, 0x01, 0x19, 0x00, 0x06, 0x36, 0x60, 0x07,
		0x36, 0x60, 0x20, 0x19, 0x00, 0x21, 0x19, 0x03, 0x66,
		0x33, 0xf3, 0x67, 0x33, 0xe4, 0xb5, 0x19, 0x04, 0xb6,
		0x19, 0x07, 0xb3, 0x33, 0x17, 0xb4, 0x32, 0xa9, 0x0f,
		0x32, 0xaa, 0xde, 0x19, 0x0a, 0xdf, 0x19, 0x0f, 0xff
	};
	static const u8 exp_upbo0[45] = {
		0x19, 0x00, 0x01, 0x19, 0x00, 0x06, 0x36, 0x60, 0x07,
		0x36, 0x60, 0x20, 0x19, 0x00, 0x21, 0x19, 0x03, 0x66,
		0x35, 0x53, 0x67, 0x34, 0x64, 0xb5, 0x19, 0x04, 0xb6,
		0x19, 0x07, 0xb3, 0x33, 0x17, 0xb4, 0x32, 0xa9, 0x0f,
		0x32, 0xaa, 0xde, 0x19, 0x0a, 0xdf, 0x19, 0x0f, 0xff
	};
	struct ecnt_vdsl2_osig_info osig, osig_nofcs;
	struct ecnt_vdsl2_soc_rx rx;
	u8 body[80], raw[128], wrapped[130];
	size_t blen, rlen, i;

	/* Hem 195B (FCS dahil) hem 193B (govde) O-SIGNATURE ayristirma */
	assert(ecnt_vdsl2_parse_o_signature(live_osig, sizeof(live_osig), &osig) == 0);
	assert(ecnt_vdsl2_parse_o_signature(live_osig, sizeof(live_osig) - 2U, &osig_nofcs) == 0);
	assert(memcmp(&osig, &osig_nofcs, sizeof(osig)) == 0);

	assert(osig.valid && osig.rev < 5U);
	assert(osig.n_ds_bands == 3U);
	assert(osig.n_us_bands == 3U);
	assert(osig.us_band_start[0] == 7U && osig.us_band_stop[0] == 32U);
	assert(osig.us_band_start[1] == 871U && osig.us_band_stop[1] == 1205U);
	assert(osig.us_band_start[2] == 1972U && osig.us_band_stop[2] == 2782U);
	assert(osig.n_us_psd_bp == 15U);
	assert(osig.max_nom_psd_ds == 491U);
	assert(osig.max_nom_atp_us == 145U);
	assert(osig.n_upbo == 2U);
	assert(osig.upbo[0].a_raw == 1650U && osig.upbo[0].b_raw == 1020U);
	assert(osig.upbo[1].a_raw == 1650U && osig.upbo[1].b_raw == 615U);
	assert(osig.kl0_ref[0] == 0U && osig.kl0_ref[1] == 0U);

	/* Senaryo 1: UPBO=1, kl0=0 (18 clamp) -> 63B + 45B BP bayt-bayt eslesme */
	blen = ecnt_vdsl2_build_r_msg1_from_osig(&osig, 0U, 495U, true, 0xe0U, 320U,
						 body, sizeof(body));
	assert(blen == 63U && body[7] == 15U);
	assert(body[3] == 0x00U && body[4] == 18U);
	assert(memcmp(body + 8, exp_upbo1_kl0_0, 45U) == 0);

	/* Senaryo 2: UPBO=1, kl0=100 -> 63B + 45B BP bayt-bayt eslesme */
	blen = ecnt_vdsl2_build_r_msg1_from_osig(&osig, 100U, 495U, true, 0xe0U, 320U,
						 body, sizeof(body));
	assert(blen == 63U && body[7] == 15U);
	assert(body[3] == 0x00U && body[4] == 100U);
	assert(memcmp(body + 8, exp_upbo1_kl0_100, 45U) == 0);

	/* osig == NULL varsayilan tablosu birebir ayni cikti vermeli */
	{
		u8 body_def[80];
		size_t dlen = ecnt_vdsl2_build_r_msg1_body(100U, 495U, 0xe0U, 320U,
							   body_def, sizeof(body_def));
		assert(dlen == blen && memcmp(body_def, body, blen) == 0);
	}

	/* Senaryo 3: UPBO=0 -> 63B + 45B BP bayt-bayt eslesme */
	blen = ecnt_vdsl2_build_r_msg1_from_osig(&osig, 0U, 495U, false, 0xe0U, 320U,
						 body, sizeof(body));
	assert(blen == 63U && body[7] == 15U);
	assert(memcmp(body + 8, exp_upbo0, 45U) == 0);

	/* rev >= 5 -> 65B (2B Rev5 uzantisi 0x00, 0x00) */
	{
		struct ecnt_vdsl2_osig_info osig_r5 = osig;
		u8 body_r5[80];
		size_t r5len;

		osig_r5.rev = 5U;
		r5len = ecnt_vdsl2_build_r_msg1_from_osig(&osig_r5, 100U, 495U, true, 0xe0U, 320U,
							 body_r5, sizeof(body_r5));
		assert(r5len == 65U && body_r5[63] == 0x00U && body_r5[64] == 0x00U);
	}

	/* Raw HDLC (0x7e'siz) + 0x7e sarmalayip RX push ile FCS-16 dogrulamasi */
	blen = ecnt_vdsl2_build_r_msg1_from_osig(&osig, 100U, 495U, true, 0xe0U, 320U,
						 body, sizeof(body));
	rlen = ecnt_vdsl2_soc_hdlc_encode_raw(body, blen, raw, sizeof(raw));
	assert(rlen >= 65U && rlen <= 67U);
	assert(raw[0] != VDSL2_SOC_FLAG_OCTET && raw[rlen - 1U] != VDSL2_SOC_FLAG_OCTET);
	wrapped[0] = VDSL2_SOC_FLAG_OCTET;
	memcpy(wrapped + 1, raw, rlen);
	wrapped[1U + rlen] = VDSL2_SOC_FLAG_OCTET;
	ecnt_vdsl2_soc_rx_init(&rx);
	for (i = 0U; i < rlen + 2U; i++)
		ecnt_vdsl2_soc_rx_push(&rx, wrapped[i]);
	assert(rx.fcs_ok_count == 1U && rx.bad_fcs_count == 0U);
	assert(rx.ok_count == 1U && rx.ok_lens[0] == blen + 2U);
	assert(memcmp(rx.ok_frames[0], body, blen) == 0);

	/* Gecersiz / kisa giris guvenlik kontrolu */
	assert(ecnt_vdsl2_parse_o_signature(live_osig, 10U, &osig) < 0);
	assert(ecnt_vdsl2_parse_o_signature(NULL, sizeof(live_osig), &osig) < 0);
	printf("[PASS] A3 O-SIGNATURE 195B + UPBO 3 senaryo bayt-bayt + raw HDLC (%zuB)\n", rlen);
}

int main(void)
{
	test_bandplan_and_bitloading();
	test_rate_estimate();
	test_fsm_showtime_and_los();
	test_iq_pwr_and_soc_hdlc();
	test_m35_tx_helpers();
	test_a3_osig_and_r_msg1_exact();
	printf("TUM VDSL2 17A BIRIM TESTLERI GECTI.\n");
	return 0;
}
