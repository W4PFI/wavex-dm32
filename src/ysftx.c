// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: YSF transmit, DN (V/D mode 2) at 4800 symbols/s on the physical layer. A header (FI 0, two DCH1:
// CSD1 = destination + source, CSD2 = downlink + uplink), communication frames FN 0..7 (FT 7) with the DCH2 by frame
// number (0 destination, 1 source, 2 downlink, 3 uplink, 4-7 blank) and five AMBE+2 voice frames each, then a
// terminator (FI 2) like the header. The encoders are the inverses of ysf.c's decoders (the same tables).
#include "ysftx.h"
#include "p25fec.h"
#include "codec.h"
#include "mini.h"

ysftx_stats_t ysftx_stats;
static ysftx_cfg_t c;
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
static int ft_now = 7;			// frames in the cycle less one: 7 for voice, 1 for a WIRES-X request
static void fich(int fi, int fn, int dt, uint8_t out[25])
{
	uint8_t f[6] = { (uint8_t)(fi << 6 | 2 << 4), (uint8_t)(fn << 3 | ft_now), (uint8_t)(dt), (uint8_t)(c.dgid & 0x7F), 0, 0 };	// CS 2, CM group; FT 7; DEV 0 (wide)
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
	fich(fi, 0, 2, fr + 5);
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
static void voice_frame(void)
{
	uint8_t fr[120], d2[25], cs[10];
	memcpy(fr, sync, 5);
	fich(1, fn, 2, fr + 5);
	if (fn == 0) csd((char *)cs, "ALL"); else if (fn == 1) csd((char *)cs, c.call); else memset(cs, ' ', 10);
	dch(cs, 10, 5, d2, 25);
	for (int b = 0; b < 5; b++) {
		memcpy(fr + 30 + 18 * b, d2 + 5 * b, 5);
		static const uint8_t silence[49] = { 0 };
		const uint8_t *p = silence;
		if (f_head != f_tail) { p = fq[f_tail % FQ]; WX_SYNC(); f_tail++; ysftx_stats.voice++; } else ysftx_stats.silence++;
		dn_field(p, fr + 30 + 18 * b + 5);
	}
	push(fr);
	fn = (fn + 1) & 7;
}

void ysftx_start(const ysftx_cfg_t *cfg)
{
	c = *cfg; ft_now = 7;
	q_head = q_tail = q_last = 0; f_head = f_tail = 0; p_head = p_tail = 0;
	memset(&ysftx_stats, 0, sizeof ysftx_stats);
	fn = 0; state = 0; want_end = 0;
	preamble();			// lead-in tone so the far end locks before the header (no "late entry")
	head_or_term(0);
}
void ysftx_stop(void) { want_end = 1; }
void ysftx_poll(void)
{
	// 1.1.3: no new mic frames once PTT is up. The mic kept feeding PCM, the frames were encoded as fast as they went
	// out, the queue never emptied, and the terminator never came: the carrier stayed up until the 3 s cut-off
	// (GitHub #13, with this fix)
	for (int ne = 0; ne < 3 && state == 0 && !want_end && p_head - p_tail >= CODEC_FRAME && f_head - f_tail < FQ; ne++) {	// 1.4: up to three a call when behind
		static int16_t pcm[CODEC_FRAME];
		for (int i = 0; i < CODEC_FRAME; i++) pcm[i] = pend[(p_tail + (uint32_t)i) & 1023];
		WX_SYNC(); p_tail += CODEC_FRAME;
		codec_encode(pcm, fq[f_head % FQ]);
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
		} else voice_frame();
	}
}
// A WIRES-X request: header, two Data FR frames (FN 0: CSD1 / CSD2; FN 1: CSD3 / the 20-byte command), terminator
static void data_frame(int fi, int fn, const uint8_t *a, const uint8_t *b)
{
	uint8_t fr[120], d1[45], d2[45];
	memcpy(fr, sync, 5);
	fich(fi, fn, 1, fr + 5);
	dch(a, 20, 9, d1, 45); dch(b, 20, 9, d2, 45);
	for (int i = 0; i < 5; i++) { memcpy(fr + 30 + 18 * i, d1 + 9 * i, 9); memcpy(fr + 30 + 18 * i + 9, d2 + 9 * i, 9); }
	push(fr);
}
// Lay a WIRES-X command of len bytes across the Data FR frames the node reassembles (WiresX.cpp process()): frame FN 1
// carries 20 bytes in DCH2 only (its DCH1 is ignored), each later frame 40 (DCH1 then DCH2). FT is the last frame number,
// so most requests are one frame (len <= 20, FT 1) and only the 28-byte search needs two (FT 2).
static void wx_send_cmd(const uint8_t *cmd, int len)
{
	int ft = len <= 20 ? 1 : 1 + (len - 20 + 39) / 40;
	if (ft > 7) ft = 7;						// FN/FT are 3 bits; 7 frames hold 260 bytes, far past anything we send
	ft_now = ft;
	q_head = q_tail = q_last = 0; f_head = f_tail = 0; p_head = p_tail = 0;
	memset(&ysftx_stats, 0, sizeof ysftx_stats);
	uint8_t csd1[20], csd2[20], blank[20], buf[20 + 6 * 40];
	memset(csd1, '*', 10); csd((char *)csd1 + 10, c.call);		// to every station, from you
	csd((char *)csd2, c.call); memset(csd2 + 10, ' ', 10);		// downlink: you; uplink: blank
	memset(blank, ' ', 20);
	memset(buf, ' ', sizeof buf);
	if (len > (int)sizeof buf) len = (int)sizeof buf;
	memcpy(buf, cmd, (size_t)len);
	data_frame(0, 0, csd1, csd2);					// header
	data_frame(1, 0, csd1, csd2);					// CSD
	data_frame(1, 1, blank, buf);					// FN 1: the command's first 20 bytes in DCH2
	for (int fn = 2; fn <= ft; fn++)				// FN 2..: DCH1 then DCH2, 40 bytes a frame
		data_frame(1, fn, buf + (fn - 2) * 40 + 20, buf + (fn - 2) * 40 + 40);
	data_frame(2, 0, csd1, csd2);					// terminator
	while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 2) ? 3 : 1); WX_SYNC(); q_head++; }	// WX_SYNC: 1.5's TX watchdog kick
	q_last = q_head;
	state = 1;
}
void ysftx_wx(const ysftx_cfg_t *cfg, const uint8_t unit[20]) { c = *cfg; wx_send_cmd(unit, 20); }
void ysftx_wx_long(const ysftx_cfg_t *cfg, const uint8_t *cmd, int len) { c = *cfg; wx_send_cmd(cmd, len); }
// The command: serial, 5D <code> 5F, then the argument from byte 5 (connect the 5-digit room ID at 5-9; ALL the page
// "01" + a 3-digit 1-based start at 5-9), ETX, a checksum (an 8-bit sum through the ETX), spaces to fill. DX and
// disconnect carry no argument, so the ETX follows 5F directly at byte 4; nodes read the argument from byte 5 regardless.
int ysftx_wx_unit(int cmd, uint32_t room, uint8_t serial, uint8_t out[20])	// cmd 1 DX/status, 2 connect, 3 disconnect, 4 list rooms
{
	static const uint8_t code[5] = { 0, 0x71, 0x23, 0x2A, 0x66 };
	if (cmd < 1 || cmd > 4 || (cmd == 2 && room > 99999) || (cmd == 4 && room > 999)) return 0;
	memset(out, ' ', 20);
	out[0] = serial; out[1] = 0x5D; out[2] = code[cmd]; out[3] = 0x5F;
	int end = 4;			// DX / disconnect carry no argument: ETX right after 5F
	if (cmd == 2) { for (int i = 10; i > 5; room /= 10) out[--i] = (uint8_t)('0' + room % 10); end = 10; }
	else if (cmd == 4) { out[5] = '0'; out[6] = '1'; for (int i = 10; i > 7; room /= 10) out[--i] = (uint8_t)('0' + room % 10); end = 10; }
	out[end] = 3;
	uint8_t s = 0; for (int i = 0; i <= end; i++) s += out[i];
	out[end + 1] = s;
	return 1;
}
// Connect to a browsed room-list entry by the exact 5-character ID the node put in the record, echoed back verbatim
// (a numeric reflector number, or a node's own code): the radio is a dumb terminal that never interprets the ID.
int ysftx_wx_connect_id(const char *id, uint8_t serial, uint8_t out[20])
{
	memset(out, ' ', 20);
	out[0] = serial; out[1] = 0x5D; out[2] = 0x23; out[3] = 0x5F;		// connect (CONN_REQ); payload (the ID) at byte 5
	for (int i = 0; i < 5 && id[i]; i++) out[5 + i] = (uint8_t)id[i];	// 5 bytes, space-padded if the stored ID is short
	out[10] = 3;
	uint8_t s = 0; for (int i = 0; i <= 10; i++) s += out[i];
	out[11] = s;
	return 1;
}
// Search the room list by name: an ALL request (5D 66 5F) whose payload is "11" (search, vs "01" for a page), a 3-digit
// 1-based start, and a 16-char search string (uppercased, space-padded); ETX and checksum follow. 28 bytes -> two frames.
int ysftx_wx_search(const char *text, uint32_t start, uint8_t serial, uint8_t out[28])
{
	if (start < 1) start = 1;
	if (start > 999) start = 999;
	memset(out, ' ', 28);
	out[0] = serial; out[1] = 0x5D; out[2] = 0x66; out[3] = 0x5F;		// ALL_REQ; byte 4 blank (the node reads from byte 5)
	out[5] = '1'; out[6] = '1';
	out[7] = (uint8_t)('0' + start / 100 % 10); out[8] = (uint8_t)('0' + start / 10 % 10); out[9] = (uint8_t)('0' + start % 10);
	for (int i = 0; i < 16 && text[i]; i++) { char ch = text[i]; out[10 + i] = (uint8_t)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch); }
	out[26] = 3;
	uint8_t s = 0; for (int i = 0; i <= 26; i++) s += out[i];
	out[27] = s;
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
#endif
