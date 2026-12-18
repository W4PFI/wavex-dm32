// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: YSF transmit, DN (V/D mode 2) at 4800 symbols/s on the physical layer. A header (FI 0, two DCH1:
// CSD1 = destination + source, CSD2 = downlink + uplink), communication frames FN 0..7 (FT 7) with the DCH2 by frame
// number (0 destination, 1 source, 2 downlink, 3 uplink, 4-7 blank) and five AMBE+2 voice frames each, then a
// terminator (FI 2) like the header. The encoders are the inverses of ysf.c's decoders (the same tables).
#include "ysftx.h"
#include "ysf_gps.h"
#include "p25fec.h"
#include "codec.h"
#include "mini.h"
#include "p25tx.h"
#include "mbe/miclimit.h"

ysftx_stats_t ysftx_stats;
static ysftx_cfg_t c;
static uint8_t gps_b[20];		// EA7JRS: our position, encoded at the start (ysf_gps_encode)
static int gb(const uint8_t *p, unsigned i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static void pb(uint8_t *p, unsigned i, int b) { if (b) p[i >> 3] |= (uint8_t)(0x80u >> (i & 7)); else p[i >> 3] &= (uint8_t)~(0x80u >> (i & 7)); }
static uint16_t crc16(const uint8_t *d, int n)
{
	uint16_t r = 0;
	for (int i = 0; i < n; i++) { r ^= (uint16_t)(d[i] << 8); for (int k = 0; k < 8; k++) r = (uint16_t)(r & 0x8000 ? (r << 1) ^ 0x1021 : r << 1); }
	return (uint16_t)~r;
}
static void whitening(uint8_t o[20]) { memset(o, 0, 20); uint16_t r = 0x1C9; for (int i = 0; i < 160; i++) { int b = r & 1; r = (uint16_t)((r >> 1) | (((r ^ (r >> 4)) & 1) << 8)); pb(o, (unsigned)i, b); } }
static void conv(const uint8_t *in, uint8_t *out, int n)
{
	int d1 = 0, d2 = 0, d3 = 0, d4 = 0, k = 0;
	for (int i = 0; i < n; i++) { int d = gb(in, (unsigned)i); pb(out, (unsigned)k++, (d + d3 + d4) & 1); pb(out, (unsigned)k++, (d + d1 + d2 + d4) & 1); d4 = d3; d3 = d2; d2 = d1; d1 = d; }
}
static void place(const uint8_t *cv, int pairs, int rows, uint8_t *out)
{
	for (int i = 0; i < pairs; i++) { int n = 40 * (i % rows) + 2 * (i / rows); pb(out, (unsigned)n, gb(cv, (unsigned)(2 * i))); pb(out, (unsigned)n + 1, gb(cv, (unsigned)(2 * i + 1))); }
}
static int ft_now = 7;			// frames in the cycle less one: 7 for voice, 1 or 2 for a WIRES-X request
static int bn_now, bt_now;		// EA7JRS: block number and blocks less one (tests: a node's long reply)
static void fich(int fi, int fn, int dt, uint8_t out[25])
{
	uint8_t f[6] = { (uint8_t)(fi << 6 | 2 << 4 | bn_now), (uint8_t)(bt_now << 6 | fn << 3 | ft_now), (uint8_t)(dt), (uint8_t)(c.dgid & 0x7F), 0, 0 };	// CS 2, CM group; FT 7; DEV 0 (wide)
	uint16_t r = crc16(f, 4); f[4] = (uint8_t)(r >> 8); f[5] = (uint8_t)r;
	uint32_t b[4] = { (uint32_t)(f[0] << 4 | f[1] >> 4), (uint32_t)((f[1] & 15) << 8 | f[2]), (uint32_t)(f[3] << 4 | f[4] >> 4), (uint32_t)((f[4] & 15) << 8 | f[5]) };
	uint8_t in[13] = { 0 };
	for (int w = 0; w < 4; w++) { uint32_t g = fec_golay24((uint16_t)b[w]); in[3 * w] = (uint8_t)(g >> 16); in[3 * w + 1] = (uint8_t)(g >> 8); in[3 * w + 2] = (uint8_t)g; }
	uint8_t cv[25] = { 0 };
	conv(in, cv, 100);
	memset(out, 0, 25);
	place(cv, 100, 5, out);
}
static void dch(const uint8_t *data, int len, int rows, uint8_t *out, int outlen)
{
	uint8_t w[20], buf[23] = { 0 };
	whitening(w);
	for (int i = 0; i < len; i++) buf[i] = data[i] ^ w[i];
	uint16_t r = crc16(buf, len); buf[len] = (uint8_t)(r >> 8); buf[len + 1] = (uint8_t)r;
	uint8_t cv[45] = { 0 };
	conv(buf, cv, (len + 2) * 8 + 4);
	memset(out, 0, (size_t)outlen);
	place(cv, (len + 2) * 8 + 4, rows, out);
}
static void dn_field(const uint8_t *params, uint8_t *field)
{
	uint8_t vch[13] = { 0 }, w[20];
	for (int k = 0; k < 27; k++) for (int r = 0; r < 3; r++) pb(vch, (unsigned)(3 * k + r), params[k]);
	for (int k = 27; k < 49; k++) pb(vch, (unsigned)(k + 54), params[k]);
	whitening(w);
	for (int i = 0; i < 13; i++) vch[i] ^= w[i];
	memset(field, 0, 13);
	for (unsigned i = 0; i < 104; i++) pb(field, 4 * (i % 26) + i / 26, gb(vch, i));
}

// ---- the symbol queue (4800/s) ----
#include "txq.h"
#define QN TXQ_N
#define q txq		// shared with the other digital transmitters (txq.h)
#define pend txpend
static volatile uint32_t q_head, q_tail, q_last;
static void push(const uint8_t *fr)
{
	for (int k = 0; k < 480; k++) q[(q_head + (uint32_t)k) % QN] = (uint8_t)((fr[k >> 2] >> (6 - 2 * (k & 3))) & 3);
	WX_SYNC(); q_head += 480;
	ysftx_stats.frames++;
}
static void preamble(void)	// 240 symbols, alternating -3 +3: the lead-in tone a commercial radio sends so the far end locks before the header
{
	for (int k = 0; k < 240; k++) q[(q_head + (uint32_t)k) % QN] = (uint8_t)(k & 1 ? 1 : 3);	// code 1 = +3, code 3 = -3
	WX_SYNC(); q_head += 240;
}
static const uint8_t sync[5] = { 0xD4, 0x71, 0xC9, 0x63, 0x4D };
static void csd(char *o, const char *s) { int n = 0; while (s[n] && n < 10) { o[n] = s[n]; n++; } while (n < 10) o[n++] = ' '; }
static void head_or_term(int fi)
{
	uint8_t fr[120], csd1[20], csd2[20], d1[45], d2[45];
	memcpy(fr, sync, 5);
	if (c.vw) ft_now = 0;			// 1.7: VW's header and terminator are FN 0 / FT 0 (ysf-air.md 8.3)
	fich(fi, 0, c.vw ? 3 : 2, fr + 5);
	csd((char *)csd1, "ALL"); csd((char *)csd1 + 10, c.call);
	memset(csd2, ' ', 20);
	dch(csd1, 20, 9, d1, 45); dch(csd2, 20, 9, d2, 45);
	for (int i = 0; i < 5; i++) { memcpy(fr + 30 + 18 * i, d1 + 9 * i, 9); memcpy(fr + 30 + 18 * i + 9, d2 + 9 * i, 9); }
	push(fr);
}

// ---- voice ----
#define FQ 20
static uint8_t fq[FQ][49];
static volatile uint32_t f_head, f_tail;
static volatile uint32_t p_head, p_tail;
void ysftx_pcm(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) pend[(p_head + (uint32_t)i) & 1023] = x[i];
	WX_SYNC(); p_head += (uint32_t)n;
	if (p_head - p_tail > 1024) p_tail = p_head - 1024;
}
static int fn, state, want_end;			// state: 0 voice frames, 1 the terminator queued
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): DTMF keys in place of the voice, for YSFGateway's commands ("A" and the
// FCS room's three digits, "#" and a room's five, "#" alone: off). A key is the AMBE+2 tone frame a Yaesu radio sends:
// the 49 parameters 1111111 0101010 0, then the key's number (0-9 A-D * #) four times in bits 16-19, 24-27, 32-35 and
// 40-43, a 1 after each of the first three (worked out from the patterns YSFGateway's DTMF.cpp looks for, all 103
// bits of each). Between keys and around them Yaesu's silence frame. DT_ON slices a key, DT_OFF between: YSFGateway
// takes a key after 4 slices alike and lets it go after 2 others; the command when the transmission ends
#define DT_LEAD 5
#define DT_ON 10
#define DT_OFF 10
#define DT_TAIL 10
static char dt_keys[8]; static int dt_n, dt_s;
static const uint8_t dt_silence[7] = { 0xF8, 0x01, 0xA9, 0x9F, 0x8C, 0xE0, 0x80 };
static int dt_index(char ch) { static const char k[] = "0123456789ABCD*#"; for (int i = 0; i < 16; i++) if (k[i] == ch) return i; return -1; }
static int dt_param(uint8_t p[49])	// the next slice's parameters; 0: the keys are over
{
	int s = dt_s++, key = -1;
	if (s >= DT_LEAD) {
		int j = s - DT_LEAD, per = DT_ON + DT_OFF;
		if (j < dt_n * per) { if (j % per < DT_ON) key = dt_index(dt_keys[j / per]); }
		else if (j >= dt_n * per + DT_TAIL) return 0;
	}
	uint8_t b[7];
	if (key < 0) memcpy(b, dt_silence, 7);
	else { uint8_t n = (uint8_t)(key << 4); b[0] = 0xFE; b[1] = 0xA8; b[2] = b[3] = b[4] = (uint8_t)(n | 8); b[5] = n; b[6] = 0; }
	for (int i = 0; i < 49; i++) p[i] = (uint8_t)gb(b, (unsigned)i);
	return 1;
}
static void voice_frame(void)
{
	uint8_t fr[120], d2[25], cs[10];
	memcpy(fr, sync, 5);
	fich(1, fn, 2, fr + 5);
	if (fn == 0) csd((char *)cs, "ALL"); else if (fn == 1) csd((char *)cs, c.call);
	else if (fn >= 6 && c.gps) memcpy(cs, gps_b + (fn - 6) * 10, 10);	// EA7JRS: our GPS, as a Yaesu's (ysf_gps.c; Settings > Share GPS)
	else memset(cs, ' ', 10);
	dch(cs, 10, 5, d2, 25);
	for (int b = 0; b < 5; b++) {
		memcpy(fr + 30 + 18 * b, d2 + 5 * b, 5);
		static const uint8_t silence[49] = { 0 };
		const uint8_t *p = silence;
		uint8_t dp[49];		// (EA7JRS: a DTMF slice; on the stack, off the deepest path)
		if (dt_n) { if (dt_param(dp)) p = dp; else { want_end = 1; p = silence; } }	// EA7JRS: DTMF keys
		else if (f_head != f_tail) { p = fq[f_tail % FQ]; WX_SYNC(); f_tail++; ysftx_stats.voice++; } else ysftx_stats.silence++;
		dn_field(p, fr + 30 + 18 * b + 5);
	}
	push(fr);
	fn = (fn + 1) & 7;
}

// ---- 1.7: VW ("Voice FR", full-rate IMBE; Discord request). As Yaesu radios send it (RadioFoundry's ysf-air.md 8.3,
// MIT, from captures): the header (FN 0 / FT 0), one frame FN 0 / FT 1 with CSD3 coded as one 160-bit unit in payload
// bits 0-359, 72 zero bits and voice in subframes 3 and 4, one frame FN 1 / FT 1 with five voice subframes, then
// FN 0 / FT 0 frames with five each, the terminator (FN 0 / FT 0). A voice subframe is P25's full-rate code word
// (p25tx.c) under P25's voice interleave (TIA-102.BAAA table 5-1, ysf.c's vw_il), no whitening ----
static const uint8_t vw_il[144] = {
	0, 7, 12, 19, 24, 31, 36, 43, 48, 55, 60, 67, 72, 79, 84, 91, 96, 103, 108, 115, 120, 127, 132, 139,
	1, 6, 13, 18, 25, 30, 37, 42, 49, 54, 61, 66, 73, 78, 85, 90, 97, 102, 109, 114, 121, 126, 133, 138,
	2, 9, 14, 21, 26, 33, 38, 45, 50, 57, 62, 69, 74, 81, 86, 93, 98, 105, 110, 117, 122, 129, 134, 141,
	3, 8, 15, 20, 27, 32, 39, 44, 51, 56, 63, 68, 75, 80, 87, 92, 99, 104, 111, 116, 123, 128, 135, 140,
	4, 11, 16, 23, 28, 35, 40, 47, 52, 59, 64, 71, 76, 83, 88, 95, 100, 107, 112, 119, 124, 131, 136, 143,
	5, 10, 17, 22, 29, 34, 41, 46, 53, 58, 65, 70, 77, 82, 89, 94, 101, 106, 113, 118, 125, 130, 137, 142,
};
static int vw_n;			// VW communications frames sent (0: the next is the CSD3 frame)
static void vw_put(uint8_t *field)	// the next voice frame (or silence) into an 18-byte subframe
{
	uint8_t s[18]; const uint8_t *cw = s;
	if (f_head != f_tail) { cw = fq[f_tail % FQ]; WX_SYNC(); f_tail++; ysftx_stats.voice++; } else { p25tx_vw_silence(s); ysftx_stats.silence++; }
	memset(field, 0, 18);
	for (int k = 0; k < 144; k++) pb(field, vw_il[k], (cw[k >> 3] >> (7 - (k & 7))) & 1);
}
static void vw_frame(void)
{
	uint8_t fr[120];
	memcpy(fr, sync, 5);
	ft_now = vw_n < 2 ? 1 : 0;
	fich(1, vw_n == 1, 3, fr + 5);
	int b = 0;
	if (vw_n == 0) {			// CSD3: four radio IDs of five (Rem1-3, then the sender's); none here: spaces
		uint8_t csd3[20], d[45];
		memset(csd3, ' ', 20);
		dch(csd3, 20, 9, d, 45);
		memcpy(fr + 30, d, 45); memset(fr + 75, 0, 9);
		b = 3;
	}
	for (; b < 5; b++) vw_put(fr + 30 + 18 * b);
	push(fr);
	if (vw_n < 2) vw_n++;
}
static miclimit_t mic_lim;		// 1.7 (GitHub #168): DN's mic chain, +12 dB with a peak limiter as P25 and VW have it
#define MIC_GAIN_Q8 1019u

void ysftx_start(const ysftx_cfg_t *cfg)
{
	c = *cfg; ft_now = 7; bn_now = bt_now = 0; dt_n = 0; vw_n = 0;
	if (c.vw) { c.gps = 0; p25tx_vw_begin(); } else miclimit_reset(&mic_lim, MIC_GAIN_Q8);	// (VW has no data channel: no position)
	if (c.gps) ysf_gps_encode(c.lat, c.lon, 0, gps_b);
	q_head = q_tail = q_last = 0; f_head = f_tail = 0; p_head = p_tail = 0;
	memset(&ysftx_stats, 0, sizeof ysftx_stats);
	fn = 0; state = 0; want_end = 0;
	preamble();			// lead-in tone so the far end locks before the header (no "late entry")
	head_or_term(0);
}
void ysftx_stop(void) { want_end = 1; }
void ysftx_dtmf(const ysftx_cfg_t *cfg, const char *keys)
{
	ysftx_start(cfg);
	int n = 0; while (keys[n] && n < (int)sizeof dt_keys && dt_index(keys[n]) >= 0) { dt_keys[n] = keys[n]; n++; }
	dt_s = 0; dt_n = n ? n : 0;
	if (!n) want_end = 1;
}
int ysftx_dtmf_done(void) { return dt_n && want_end; }
void ysftx_poll(void)
{
	// 1.1.3: no new mic frames once PTT is up. The mic kept feeding PCM, the frames were encoded as fast as they went
	// out, the queue never emptied, and the terminator never came: the carrier stayed up until the 3 s cut-off
	// (GitHub #13, with this fix)
	for (int ne = 0; ne < 3 && state == 0 && !want_end && !dt_n && p_head - p_tail >= CODEC_FRAME && f_head - f_tail < FQ; ne++) {	// 1.4: up to three a call when behind
		static int16_t pcm[CODEC_FRAME];
		for (int i = 0; i < CODEC_FRAME; i++) pcm[i] = pend[(p_tail + (uint32_t)i) & 1023];
		WX_SYNC(); p_tail += CODEC_FRAME;
		if (c.vw) p25tx_vw_frame(pcm, fq[f_head % FQ]);	// 1.7: VW's full-rate code word (18 bytes of the slot)
		else { miclimit_block(&mic_lim, MIC_GAIN_Q8, pcm, pcm, CODEC_FRAME); codec_encode(pcm, fq[f_head % FQ]); }
		WX_SYNC(); f_head++;
	}
	if (state) return;
	uint32_t queued = q_head - q_tail;
	if (QN - queued > 480 && (f_head - f_tail >= 5 || queued < 2 * 144 || want_end)) {
		if (want_end && f_head == f_tail) {
			head_or_term(2);
			while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 2) ? 3 : 1); WX_SYNC(); q_head++; }
			q_last = q_head;
			state = 1;
		} else if (c.vw) vw_frame(); else voice_frame();
	}
}
// A WIRES-X request: header, Data FR frames (FN 0: CSD1 / CSD2; FN 1: CSD3 / the command's first 20 bytes; EA7JRS:
// FN 2: its next 40, for a search by name), terminator
static void data_frame(int fi, int fn, const uint8_t *a, const uint8_t *b)
{
	uint8_t fr[120], d1[45], d2[45];
	memcpy(fr, sync, 5);
	fich(fi, fn, 1, fr + 5);
	dch(a, 20, 9, d1, 45); dch(b, 20, 9, d2, 45);
	for (int i = 0; i < 5; i++) { memcpy(fr + 30 + 18 * i, d1 + 9 * i, 9); memcpy(fr + 30 + 18 * i + 9, d2 + 9 * i, 9); }
	push(fr);
}
void ysftx_wx(const ysftx_cfg_t *cfg, const uint8_t *unit, int len)
{
	c = *cfg; ft_now = len > 20 ? 2 : 1; bn_now = bt_now = 0; dt_n = 0;
	q_head = q_tail = q_last = 0; f_head = f_tail = 0; p_head = p_tail = 0;
	memset(&ysftx_stats, 0, sizeof ysftx_stats);
	uint8_t csd1[20], csd2[20], csd3[20];
	memset(csd1, '*', 10); csd((char *)csd1 + 10, c.call);		// to every station, from you
	csd((char *)csd2, c.call); memset(csd2 + 10, ' ', 10);		// downlink: you; uplink: blank
	memset(csd3, ' ', 20);
	preamble();			// 1.7 (GitHub #159, a Pi-Star hotspot saw nothing of a room search): the lead-in, as for voice
	data_frame(0, 0, csd1, csd2);
	data_frame(1, 0, csd1, csd2);
	data_frame(1, 1, csd3, unit);
	if (len > 20) data_frame(1, 2, unit + 20, unit + 40);
	data_frame(2, 0, csd1, csd2);
	while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 2) ? 3 : 1); WX_SYNC(); q_head++; }
	q_last = q_head;
	state = 1;
}
// the command: serial, 5D <code> 5F, (connect: the room ID as 5 digits at 5-9), ETX, a checksum; spaces after.
// EA7JRS: 4 the node's rooms ("01" and the first wanted, 3 digits), 5 rooms whose name has this in it ("11", the first
// wanted, the name in 16), as YSFGateway's WiresX.cpp reads them. The length to send (20, or 60 for a search)
static void digits(uint8_t *o, int n, uint32_t v) { for (int i = n; i > 0; v /= 10) o[--i] = (uint8_t)('0' + v % 10); }
int ysftx_wx_req(int cmd, uint32_t arg, const char *name, uint8_t serial, uint8_t out[60])
{
	static const uint8_t code[6] = { 0, 0x71, 0x23, 0x2A, 0x66, 0x66 };
	if (cmd < 1 || cmd > 5 || (cmd == 2 && arg > 99999) || (cmd >= 4 && (arg < 1 || arg > 999))) return 0;
	memset(out, ' ', 60);
	out[0] = serial; out[1] = 0x5D; out[2] = code[cmd]; out[3] = 0x5F;
	int end = 4;
	if (cmd == 2) { digits(out + 5, 5, arg); end = 10; }
	else if (cmd == 4) { out[5] = '0'; out[6] = '1'; digits(out + 7, 3, arg); end = 10; }
	else if (cmd == 5) {
		out[5] = '1'; out[6] = '1'; digits(out + 7, 3, arg);
		for (int i = 0; i < 16 && name && name[i]; i++) out[10 + i] = (uint8_t)(name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i]);
		end = 26;
	}
	out[end] = 3;
	uint8_t s = 0; for (int i = 0; i <= end; i++) s += out[i];
	out[end + 1] = s;
	return end + 2 > 20 ? 60 : 20;
}
int ysftx_wx_unit(int cmd, uint32_t room, uint8_t serial, uint8_t out[20])
{
	uint8_t u[60];
	if (cmd < 1 || cmd > 3 || ysftx_wx_req(cmd, room, 0, serial, u) != 20) return 0;
	memcpy(out, u, 20); return 1;
}
// Connect to a browsed room by its exact ID string, echoed back at byte 5 (so a non-numeric node code like "***P0" works,
// not just a 5-digit room number): the CONN_REQ command "5D 23 5F", the 5-char ID, ETX and an 8-bit checksum through it.
int ysftx_wx_connect_id(const char *id, uint8_t serial, uint8_t out[20])
{
	memset(out, ' ', 20);
	out[0] = serial; out[1] = 0x5D; out[2] = 0x23; out[3] = 0x5F;		// connect (CONN_REQ); the ID at byte 5
	for (int i = 0; i < 5 && id[i]; i++) out[5 + i] = (uint8_t)id[i];	// 5 bytes, space-padded if the stored ID is short
	out[10] = 3;
	uint8_t s = 0; for (int i = 0; i <= 10; i++) s += out[i];
	out[11] = s;
	return 1;
}
int ysftx_chunk(uint8_t out[36])
{
	if (q_head - q_tail < 144) return 0;
	for (int i = 0; i < 36; i++) {
		uint8_t b = 0;
		for (int j = 0; j < 4; j++) b = (uint8_t)(b << 2 | q[(q_tail + (uint32_t)(4 * i + j)) % QN]);
		out[i] = b;
	}
	WX_SYNC(); q_tail += 144;
	return q_last && q_tail >= q_last ? 2 : 1;
}
#ifdef YSFTX_TEST
void ysftx_test_frame(int fi, int fn, int ft, const uint8_t *a, const uint8_t *b) { ft_now = ft; q_last = 0; data_frame(fi, fn, a, b); }
// EA7JRS: a frame as a Yaesu radio sends it, with its DCH data given: DN (V/D mode 2, 10 bytes) or V/D mode 1 (20)
void ysftx_test_vd(const ysftx_cfg_t *cfg, int vd1, int fn, int ft, const uint8_t *d)
{
	static const uint8_t silence[49] = { 0 };
	uint8_t fr[120], dc[45];
	c = *cfg; ft_now = ft; q_last = 0;
	memset(fr, 0, sizeof fr); memcpy(fr, sync, 5);
	fich(1, fn, vd1 ? 0 : 2, fr + 5);
	if (vd1) { dch(d, 20, 9, dc, 45); for (int b = 0; b < 5; b++) memcpy(fr + 30 + 18 * b, dc + 9 * b, 9); }
	else { dch(d, 10, 5, dc, 25); for (int b = 0; b < 5; b++) { memcpy(fr + 30 + 18 * b, dc + 5 * b, 5); dn_field(silence, fr + 30 + 18 * b + 5); } }
	push(fr);
	while (q_head % 144) { q[q_head % QN] = 1; q_head++; }	// (whole chunks: the test reads 576 symbols a frame, 480 of them)
}
// EA7JRS: the DN frames ysftx sends with Share GPS: frames 6 and 7 carry our position
void ysftx_test_voice(const ysftx_cfg_t *cfg, int f) { c = *cfg; fn = f; voice_frame(); while (q_head % 144) { q[q_head % QN] = 1; q_head++; } }
void ysftx_test_block(int bn, int bt) { bn_now = bn; bt_now = bt; }	// EA7JRS: the block of the frames after it
void ysftx_test_reset(void) { q_head = q_tail = q_last = 0; state = 0; }	// EA7JRS: an empty queue
#endif
