// SPDX-License-Identifier: GPL-2.0
/* Host birim testi: econet_dmt_ghs.c (G.994.1 FCS-16, encode/decode, FSM) */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "../src/econet_dmt_ghs.h"

static void test_fcs_and_codec(void)
{
	struct ecnt_ghs_frame in, out;
	u8 raw[128];
	size_t raw_len = 0;

	memset(&in, 0, sizeof(in));
	in.msg_type = GHS_MSG_CL;
	in.revision = GHS_STD_ID_REVISION;
	in.caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS | GHS_CAP_GINP;
	in.country_id = 0x54; /* 'T' */
	in.payload_len = 3;
	in.payload[0] = 0xaa;
	in.payload[1] = 0x55;
	in.payload[2] = 0x11;

	assert(ecnt_ghs_encode_frame(&in, raw, sizeof(raw), &raw_len) == 0);
	assert(raw_len == 10);
	assert(ecnt_ghs_fcs16_verify(raw, raw_len));
	assert(ecnt_ghs_decode_frame(raw, raw_len, &out) == 0);
	assert(out.msg_type == in.msg_type);
	assert(out.caps == in.caps);
	assert(out.payload_len == 3 && memcmp(out.payload, in.payload, 3) == 0);

	/* Tek bit bozulan cerceve reddedilmeli */
	raw[2] ^= 0x01;
	assert(!ecnt_ghs_fcs16_verify(raw, raw_len));
	assert(ecnt_ghs_decode_frame(raw, raw_len, &out) == -EBADMSG);
	printf("[PASS] FCS-16 & codec & tek-bit hata tespiti\n");
}

static void test_vdsl2_handshake(void)
{
	struct ecnt_ghs_ctx ctx;
	struct ecnt_ghs_frame cl = { .msg_type = GHS_MSG_CL,
				     .caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS };
	struct ecnt_ghs_frame ms = { .msg_type = GHS_MSG_MS,
				     .caps = GHS_CAP_VDSL2 };

	ecnt_ghs_init(&ctx, GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS | GHS_CAP_GINP, 3);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_START, NULL) == 0);
	assert(ctx.state == GHS_STATE_R_TONES_REQ);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	assert(ctx.state == GHS_STATE_C_TONES_WAIT);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_C_TONES_DETECTED, NULL) == 0);
	assert(ctx.state == GHS_STATE_RX_CL);

	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &cl) == 0);
	assert(ctx.state == GHS_STATE_TX_CLR);
	assert(ctx.tx_pending && ctx.tx_frame.msg_type == GHS_MSG_CLR);
	assert(ctx.tx_frame.caps == (GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS));
	{
		u8 sp1 = 0, np2 = 0;

		assert(ctx.tx_frame.payload_len == 4);
		assert(ecnt_ghs_parse_std_tlv(ctx.tx_frame.payload,
					      ctx.tx_frame.payload_len,
					      &sp1, &np2) == 0);
		assert(sp1 == (GHS_SPAR1_G993_2_VDSL2 | GHS_SPAR1_G992_5_ADSL2P));
		assert(np2 == (GHS_NPAR2_PROFILE_17A | GHS_NPAR2_PTM_TC));
	}

	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	assert(ctx.state == GHS_STATE_RX_MS);

	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &ms) == 0);
	assert(ctx.state == GHS_STATE_TX_ACK);
	assert(ctx.tx_pending && ctx.tx_frame.msg_type == GHS_MSG_ACK1);
	assert(ctx.tx_frame.payload_len == 4);

	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	assert(ctx.state == GHS_STATE_HANDOFF_VDSL2);
	printf("[PASS] Tam G.994.1 -> VDSL2 handoff senaryosu\n");
}

static void test_timeout_and_mismatch(void)
{
	struct ecnt_ghs_ctx ctx;
	struct ecnt_ghs_frame cl = { .msg_type = GHS_MSG_CL, .caps = GHS_CAP_ADSL2PLUS };
	struct ecnt_ghs_frame ms_bad = { .msg_type = GHS_MSG_MS, .caps = GHS_CAP_ADSL2PLUS };

	ecnt_ghs_init(&ctx, GHS_CAP_VDSL2, 2);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_START, NULL) == 0);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TIMEOUT, NULL) == 0);
	assert(ctx.state == GHS_STATE_R_TONES_REQ);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TIMEOUT, NULL) == -ETIMEDOUT);
	assert(ctx.state == GHS_STATE_FAILED);

	/* Ortak mod yok -> NAK_NS */
	ecnt_ghs_init(&ctx, GHS_CAP_VDSL2, 3);
	ctx.state = GHS_STATE_RX_CL;
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &cl) == 0);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_TONE_TX_DONE, NULL) == 0);
	assert(ecnt_ghs_fsm_step(&ctx, GHS_EV_FRAME_RX, &ms_bad) == -EPROTONOSUPPORT);
	assert(ctx.tx_pending && ctx.tx_frame.msg_type == GHS_MSG_NAK_NS);
	assert(ctx.state == GHS_STATE_FAILED);
	printf("[PASS] Timeout ve ortak mod uyumsuzlugu (NAK-NS)\n");
}

static void test_std_tlv(void)
{
	u8 tlv[8], sp1 = 0, np2 = 0;
	size_t tlen = 0;

	assert(ecnt_ghs_build_std_tlv(
		       GHS_SPAR1_G993_2_VDSL2 | GHS_SPAR1_G992_5_ADSL2P,
		       GHS_NPAR2_PROFILE_17A | GHS_NPAR2_PTM_TC,
		       tlv, sizeof(tlv), &tlen) == 0);
	assert(tlen == 4);
	assert(ecnt_ghs_parse_std_tlv(tlv, tlen, &sp1, &np2) == 0);
	assert(sp1 == (GHS_SPAR1_G993_2_VDSL2 | GHS_SPAR1_G992_5_ADSL2P));
	assert(np2 == (GHS_NPAR2_PROFILE_17A | GHS_NPAR2_PTM_TC));
	assert(ecnt_ghs_parse_std_tlv(tlv, 2, &sp1, &np2) == -ENODATA);
	printf("[PASS] G.994.1 SPar(1)/NPar(2) TLV kodla-coz\n");
}

static void test_hdlc_bitstream(void)
{
	struct ecnt_ghs_frame tx, rx;
	struct ecnt_ghs_hdlc_rx hrx;
	u8 raw[64], bits[512];
	size_t raw_len = 0, bits_len = 0, i;
	int got = 0;

	memset(&tx, 0, sizeof(tx));
	tx.msg_type = GHS_MSG_CL;
	tx.revision = GHS_STD_ID_REVISION;
	tx.caps = GHS_CAP_VDSL2 | GHS_CAP_ADSL2PLUS;
	/* Bit-stuffing tetiklemek icin ardisik 0xff bayti ekle */
	tx.payload_len = 2;
	tx.payload[0] = 0xff;
	tx.payload[1] = 0xfe;

	assert(ecnt_ghs_encode_frame(&tx, raw, sizeof(raw), &raw_len) == 0);
	assert(ecnt_ghs_hdlc_encode_bits(raw, raw_len, bits, sizeof(bits), &bits_len) == 0);
	assert(bits_len > raw_len * 8 + 16); /* stuffing eklendigi dogrulansin */

	ecnt_ghs_hdlc_rx_init(&hrx);
	/* Baslangicta 3 gurultu biti + gecerli HDLC bit akisi */
	assert(ecnt_ghs_hdlc_rx_push_bit(&hrx, 0, &rx) == 0);
	assert(ecnt_ghs_hdlc_rx_push_bit(&hrx, 1, &rx) == 0);
	assert(ecnt_ghs_hdlc_rx_push_bit(&hrx, 0, &rx) == 0);
	for (i = 0; i < bits_len; i++) {
		int rc = ecnt_ghs_hdlc_rx_push_bit(&hrx, bits[i], &rx);

		if (rc == 1)
			got++;
	}
	assert(got == 1);
	assert(hrx.flags_seen == 2 && hrx.fcs_ok_count == 1 && hrx.frames_ok == 1 && hrx.frames_bad_fcs == 0);
	assert(hrx.last_fcs_ok && hrx.last_raw_len == raw_len);
	assert(rx.msg_type == GHS_MSG_CL && rx.payload_len == 2);
	assert(rx.payload[0] == 0xff && rx.payload[1] == 0xfe);

	/* Gercek ITU-T G.994.1 tarzi plen olmayan ham HDLC cercevesi (saf fcs_ok=1) */
	{
		u8 std_cl[6] = { 0x00, 0x01, 0x81, 0x01, 0x00, 0x00 };
		u16 fcs = ecnt_ghs_fcs16(std_cl, 4);

		std_cl[4] = (u8)(fcs & 0xff);
		std_cl[5] = (u8)((fcs >> 8) & 0xff);
		assert(ecnt_ghs_hdlc_encode_bits(std_cl, 6, bits, sizeof(bits), &bits_len) == 0);
		ecnt_ghs_hdlc_rx_init(&hrx);
		for (i = 0; i < bits_len; i++)
			ecnt_ghs_hdlc_rx_push_bit(&hrx, bits[i], &rx);
		assert(hrx.fcs_ok_count == 1 && hrx.last_fcs_ok && hrx.last_raw_len == 6);
		assert(memcmp(hrx.last_raw, std_cl, 6) == 0);
	}

	/* 7 ardisik '1' -> abort (-EPIPE) */
	ecnt_ghs_hdlc_rx_init(&hrx);
	hrx.in_frame = true;
	{
		int last = 0;

		for (i = 0; i < 7; i++)
			last = ecnt_ghs_hdlc_rx_push_bit(&hrx, 1, &rx);
		assert(last == -EPIPE && hrx.aborts == 1 && !hrx.in_frame);
	}
	printf("[PASS] HDLC 0x7e flag, bit-stuffing/unstuffing ve abort\n");
}

static void emit_dpsk_octet_8sym(struct ecnt_ghs_stock_dpsk_rx *drx,
				 struct ecnt_ghs_octet_hdlc_rx *hdlc,
				 u8 octet, u8 mode, bool inject_1sym_glitch,
				 u32 *galf_hits)
{
	int b, s;

	for (b = 0; b < 8; b++) {
		u8 bit = (octet >> b) & 1U;

		for (s = 0; s < 8; s++) {
			u8 eff_bit = bit;
			u8 sym3, raw, out_b = 0;

			/* 8 sembolde 1 bozuk ornek -> ones=7>=6 (1) veya ones=1<6 (0) tolere edilmeli */
			if (inject_1sym_glitch && s == 3)
				eff_bit ^= 1U;
			sym3 = eff_bit ? 7U : 0U;
			raw = (mode == 1U) ? sym3 : (u8)(sym3 << 3);
			if (ecnt_ghs_stock_dpsk_rx_push(drx, raw, mode, &out_b)) {
				if (out_b == GHS_GALF_OCTET && galf_hits)
					(*galf_hits)++;
				ecnt_ghs_octet_hdlc_rx_push(hdlc, out_b);
			}
		}
	}
}

static void test_stock_dpsk_and_octet_hdlc(void)
{
	/* Gercek G.994.1 CL tarzi payload: 0xff, 0x7e (flag), 0x7d (esc), 0x81 icerir */
	u8 cl_body[10] = { 0x00, 0x01, 0x81, 0xff, 0x7e, 0x7d, 0x01, 0x20, 0x00, 0x00 };
	u16 fcs = ecnt_ghs_fcs16(cl_body, 8);
	u8 wire[64];
	size_t wire_len = 0, i;
	u8 mode;

	cl_body[8] = (u8)(fcs & 0xffU);
	cl_body[9] = (u8)((fcs >> 8) & 0xffU);
	assert(ecnt_ghs_octet_hdlc_encode(cl_body, sizeof(cl_body), wire,
					  sizeof(wire), &wire_len) == 0);
	/* 0x7e ve 0x7d escape edildigi icin wire_len = 10 + 2(flags) + 2(esc) = 14 */
	assert(wire_len == 14U);

	for (mode = 0; mode <= 1; mode++) {
		struct ecnt_ghs_stock_dpsk_rx drx;
		struct ecnt_ghs_octet_hdlc_rx hdlc;
		u32 galf_hits = 0;
		u8 dummy_b = 0;
		int k;

		ecnt_ghs_stock_dpsk_rx_init(&drx, GHS_GALF_OCTET);
		ecnt_ghs_octet_hdlc_rx_init(&hdlc);

		/* 1. C-TONES (32 sembol modulesiz 0) */
		for (k = 0; k < 32; k++)
			assert(!ecnt_ghs_stock_dpsk_rx_push(&drx, 0x00U, mode, &dummy_b));

		/* 2. C-GALF1 (3x 0x81) -> ilk 0x81 sonunda kenar+bayt kilitlenmeli */
		emit_dpsk_octet_8sym(&drx, &hdlc, GHS_GALF_OCTET, mode, false, &galf_hits);
		emit_dpsk_octet_8sym(&drx, &hdlc, GHS_GALF_OCTET, mode, true, &galf_hits);
		emit_dpsk_octet_8sym(&drx, &hdlc, GHS_GALF_OCTET, mode, true, &galf_hits);
		assert(drx.edges_locked == 1U && drx.byte_synced == 1U);
		assert(galf_hits == 3U && hdlc.galf_seen == 3U);

		/* 3. C-FLAG1 (2x 0x7e) + byte-stuffed CL + FCS-16 (1-sembol gurultulu!) */
		emit_dpsk_octet_8sym(&drx, &hdlc, GHS_HDLC_FLAG, mode, true, &galf_hits);
		for (i = 0; i < wire_len; i++)
			emit_dpsk_octet_8sym(&drx, &hdlc, wire[i], mode, true, &galf_hits);

		assert(hdlc.fcs_ok_count == 1U);
		assert(hdlc.frames_bad_fcs == 0U);
		assert(hdlc.first_ok_len == sizeof(cl_body));
		assert(memcmp(hdlc.first_ok_raw, cl_body, sizeof(cl_body)) == 0);
	}
	printf("[PASS] Stok GhsDpskRx (0xf8->0x81->0x7e) + G.994.1 byte-stuffed HDLC (0x7d^0x20)\n");
}

static void test_itu_clr_ms_cl_ack(void)
{
	u8 wire_clr[128], wire_ms[128], wire_ack2[32], wire_cl[128], wire_ack1[32];
	size_t len_clr = 0, len_ms = 0, len_ack2 = 0, len_cl = 0, len_ack1 = 0, i;
	struct ecnt_ghs_octet_hdlc_rx rx;
	struct ecnt_ghs_itu_info info;
	/* Sentetik DSLAM CL (0x02, Rev 2, BDCM, VDSL2 17a) + ACK(1) (0x10 0x01) */
	static const u8 cl_body[] = {
		GHS_ITU_MSG_CL, 0x02U,
		0xb5U, 0x00U, 'B', 'D', 'C', 'M', 0x00U, 0x01U,
		0x80U, 0x80U, 0x84U,
		0x00U, 0x00U, 0x00U, 0x00U, 0xa0U,
		0x72U, 0x11U, 0x43U, 0x3fU, 0x41U, 0x4dU,
		0x3fU, 0x0fU, 0x00U, 0x00U, 0x43U, 0x07U, 0xc3U,
	};
	static const u8 ack1_body[] = { GHS_ITU_MSG_ACK1, 0x01U };

	assert(ecnt_ghs_build_itu_clr_vdsl2(wire_clr, sizeof(wire_clr), &len_clr) == 0);
	assert(ecnt_ghs_build_itu_ms_vdsl2_17a(wire_ms, sizeof(wire_ms), &len_ms) == 0);
	assert(ecnt_ghs_build_itu_ack2(wire_ack2, sizeof(wire_ack2), &len_ack2) == 0);
	assert(ecnt_ghs_build_itu_wire(cl_body, sizeof(cl_body), 1U, wire_cl, sizeof(wire_cl), &len_cl) == 0);
	assert(ecnt_ghs_build_itu_wire(ack1_body, sizeof(ack1_body), 1U, wire_ack1, sizeof(wire_ack1), &len_ack1) == 0);

	/* 1. Kendi urettigimiz CLR + MS + ACK(2) cercevelerini geri cozup dogrula */
	ecnt_ghs_octet_hdlc_rx_init(&rx);
	for (i = 0; i < len_clr; i++)
		ecnt_ghs_octet_hdlc_rx_push(&rx, wire_clr[i]);
	for (i = 0; i < len_ms; i++)
		ecnt_ghs_octet_hdlc_rx_push(&rx, wire_ms[i]);
	for (i = 0; i < len_ack2; i++)
		ecnt_ghs_octet_hdlc_rx_push(&rx, wire_ack2[i]);
	assert(rx.fcs_ok_count == 3U && rx.frames_bad_fcs == 0U && rx.ok_count == 3U);

	assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[0], rx.ok_lens[0], &info) == 0);
	assert(info.msg_code == GHS_ITU_MSG_CLR && info.has_vendor && info.has_vdsl2);
	assert(memcmp(&info.vendor_id[2], "OPEN", 4) == 0);

	assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[1], rx.ok_lens[1], &info) == 0);
	assert(info.msg_code == GHS_ITU_MSG_MS && !info.has_vendor);

	assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[2], rx.ok_lens[2], &info) == 0);
	assert(info.is_ack2);

	/* 2. Sentetik DSLAM CL + ACK(1) coklu cerceve alimi ve cozumlemesi */
	ecnt_ghs_octet_hdlc_rx_init(&rx);
	for (i = 0; i < len_cl; i++)
		ecnt_ghs_octet_hdlc_rx_push(&rx, wire_cl[i]);
	for (i = 0; i < len_ack1; i++)
		ecnt_ghs_octet_hdlc_rx_push(&rx, wire_ack1[i]);
	assert(rx.fcs_ok_count == 2U && rx.frames_bad_fcs == 0U && rx.ok_count == 2U);

	assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[0], rx.ok_lens[0], &info) == 0);
	assert(info.is_cl_final && info.has_vendor && info.has_vdsl2);
	assert(memcmp(&info.vendor_id[2], "BDCM", 4) == 0);

	assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[1], rx.ok_lens[1], &info) == 0);
	assert(info.is_ack1);

	/* 3. M29: MR(0x01, rev=2) ve ACK(1)(0x10, rev=2) wire + round-trip FCS testi */
	{
		u8 wire_mr[32], wire_a1[32];
		size_t len_mr = 0, len_a1 = 0;

		assert(ecnt_ghs_build_itu_mr(0x02U, wire_mr, sizeof(wire_mr), &len_mr) == 0);
		assert(len_mr >= 6U);
		assert(ecnt_ghs_build_itu_ack1(0x02U, wire_a1, sizeof(wire_a1), &len_a1) == 0);
		assert(len_a1 >= 6U);

		ecnt_ghs_octet_hdlc_rx_init(&rx);
		for (i = 0; i < len_mr; i++)
			ecnt_ghs_octet_hdlc_rx_push(&rx, wire_mr[i]);
		for (i = 0; i < len_a1; i++)
			ecnt_ghs_octet_hdlc_rx_push(&rx, wire_a1[i]);
		assert(rx.fcs_ok_count == 2U && rx.frames_bad_fcs == 0U && rx.ok_count == 2U);
		assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[0], rx.ok_lens[0], &info) == 0);
		assert(info.msg_code == GHS_ITU_MSG_MR && info.revision == 2U);
		assert(ecnt_ghs_parse_itu_frame(rx.ok_frames[1], rx.ok_lens[1], &info) == 0);
		assert(info.msg_code == GHS_ITU_MSG_ACK1 && info.revision == 2U && info.is_ack1);
	}

	/* 4. M28 gercek canli BDCM 58B CL cercevesi regresyon testi */
	{
		static const u8 live_bdcm_cl[58] = {
			0x02, 0x02, 0xb5, 0x00, 0x42, 0x44, 0x43, 0x4d, 0xa4, 0xa1,
			0x80, 0x80, 0x84, 0x00, 0x00, 0x00, 0x00, 0xa0, 0x56, 0x17,
			0x42, 0x00, 0x41, 0x00, 0x12, 0x35, 0x00, 0x0d, 0x27, 0x00,
			0x2b, 0x1e, 0x00, 0x1e, 0x74, 0x00, 0x0d, 0x1b, 0x00, 0x00,
			0x21, 0x00, 0x1e, 0x29, 0x00, 0x13, 0x00, 0x00, 0x3d, 0x37,
			0x00, 0x2b, 0x69, 0x4d, 0x01, 0xc3, 0xee, 0x3b,
		};
		assert(ecnt_ghs_fcs16(live_bdcm_cl, sizeof(live_bdcm_cl) - 2U) == 0x3beeU);
		assert(ecnt_ghs_parse_itu_frame(live_bdcm_cl, sizeof(live_bdcm_cl), &info) == 0);
		assert(info.is_cl_final && info.has_vendor && info.has_vdsl2);
		assert(memcmp(&info.vendor_id[2], "BDCM", 4) == 0);
	}

	/* 5. M29 gercek canli BDCM 19B MS cercevesi (VDSL2 17a + PTM-TC) regresyon testi */
	{
		static const u8 live_bdcm_ms[19] = {
			0x00, 0x02, 0x80, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00, 0xa0,
			0x52, 0x01, 0x42, 0x00, 0x41, 0x01, 0xc0, 0xbd, 0xcb,
		};
		assert(ecnt_ghs_fcs16(live_bdcm_ms, sizeof(live_bdcm_ms) - 2U) == 0xcbbdU);
		assert(ecnt_ghs_parse_itu_frame(live_bdcm_ms, sizeof(live_bdcm_ms), &info) == 0);
		assert(info.msg_code == GHS_ITU_MSG_MS && info.revision == 2U);
		assert(!info.has_vendor && info.has_vdsl2);
	}

	printf("[PASS] ITU-T G.994.1 VDSL2 17a CLR/MR/MS/ACK(1)/ACK(2) & canli BDCM CL+MS (M30)\n");
}

int main(void)
{
	test_fcs_and_codec();
	test_vdsl2_handshake();
	test_timeout_and_mismatch();
	test_std_tlv();
	test_hdlc_bitstream();
	test_stock_dpsk_and_octet_hdlc();
	test_itu_clr_ms_cl_ack();
	printf("TUM G.994.1 BIRIM TESTLERI GECTI.\n");
	return 0;
}
