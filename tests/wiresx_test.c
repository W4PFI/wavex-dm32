// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WIRES-X lists and DTMF to YSFGateway, over the air (symbols, FEC and all):
// - our requests for the node's rooms ("all") and for rooms by name (a 60-byte search) come out as YSFGateway's
//   WiresX.cpp collects and checks them;
// - a node's long reply, built and cut into blocks the way WiresX.cpp's sendAllReply / sendSearchReply / createReply
//   do it (several blocks, a 0 put first in frame 1 of the later ones), fills ysf_wx_list with the rooms and the
//   total; a search that finds none; a frame lost: cut short;
// - our DTMF keys (ysftx_dtmf) are read by YSFGateway's own DN decoder (DTMF.cpp's patterns and rules, copied below:
//   G4KLX's YSFClients, GPL-2.0-or-later): "A290" links FCS00290, "#12345" room 12345, "#" unlinks.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/ysf.c"
#include "../src/ysftx.h"
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
void codec_decode(const uint8_t *bits, int16_t *pcm) { (void)bits; memset(pcm, 0, 320); }
void imbe_init(void) {}
void imbe_decode(int16_t *v, int16_t *pcm) { (void)v; memset(pcm, 0, 320); }
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { (void)cw; (void)v; *e0 = 0; return 0; }
int p25_codeword_vector_soft(const uint8_t *cw, const uint8_t *r, int16_t *v, int *e0) { (void)cw; (void)r; (void)v; *e0 = 0; return 0; }
const uint8_t *fsk4_rel_of(const int8_t *s) { (void)s; return 0; }
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; }
int fsk4_locked(void) { return 1; }
int codec_ready(void) { return 1; }
void p25tx_vw_begin(void) {}		// 1.7: VW's voice (p25tx.c), not used here
void p25tx_vw_frame(int16_t *pcm, uint8_t cw[18]) { (void)pcm; memset(cw, 0, 18); }
void p25tx_vw_silence(uint8_t cw[18]) { memset(cw, 0, 18); }
void codec_encode(const int16_t *pcm, uint8_t *bits) { (void)pcm; memset(bits, 0, 49); }
void ysftx_test_frame(int fi, int fn, int ft, const uint8_t *a, const uint8_t *b);
void ysftx_test_block(int bn, int bt);
void ysftx_test_reset(void);

static int fails, checks;
static void check(const char *what, int ok) { checks++; if (ok) printf("ok   %s\n", what); else { printf("FAIL %s\n", what); fails++; } }

// ---- the symbols out, a frame at a time, to a function ----
static const int8_t sym[4] = { 1, 3, -1, -3 };
static int8_t fs[480]; static int fs_n, fs_skip;	// fs_skip: the lead-in tone before the header (ysftx_start)
static void (*on_frame)(const int8_t *s);
static void rx_frame(const int8_t *s) { frame(s, 480); }
static int drain(void)		// 2: the transmission is over
{
	uint8_t o[36]; int r;
	while ((r = ysftx_chunk(o))) {
		for (int i = 0; i < 144; i++) { if (fs_skip) { fs_skip--; continue; } fs[fs_n++] = sym[(o[i >> 2] >> (6 - 2 * (i & 3))) & 3]; if (fs_n == 480) { on_frame(fs); fs_n = 0; } }
		if (r == 2) return 2;
	}
	return 0;
}
static void bytes_of(const int8_t *s, uint8_t b[120]) { memset(b, 0, 120); for (int k = 0; k < 480; k++) b[k >> 2] |= (uint8_t)(dibit(s[k]) << (6 - 2 * (k & 3))); }

// ---- 1. a request, as WiresX.cpp collects it (frame 1: DCH2 at 0; frame n: DCH1 and DCH2 at (n - 2) * 40 + 20) ----
static uint8_t cmd[100]; static int cmd_fn;
static void req_frame(const int8_t *s)
{
	uint8_t b[120], c1[45], c2[45], d1[20], d2[20];
	bytes_of(s, b);
	if (!fich(b + 5) || ysf.fi != 1 || ysf.dt != 1 || ysf.fn == 0) return;
	const uint8_t *pl = b + 30;
	for (int i = 0; i < 5; i++) { memcpy(c1 + 9 * i, pl + 18 * i, 9); memcpy(c2 + 9 * i, pl + 18 * i + 9, 9); }
	int ok1 = dch(c1, 20, 1, d1), ok2 = dch(c2, 20, 1, d2);
	if (ysf.fn == 1) { if (ok2) memcpy(cmd, d2, 20); }
	else if (ok1 && ok2) { memcpy(cmd + (ysf.fn - 2) * 40 + 20, d1, 20); memcpy(cmd + (ysf.fn - 2) * 40 + 40, d2, 20); }
	if (ysf.fn == ysf.ft) cmd_fn = ysf.fn;
}
static int req_valid(void)	// WiresX.cpp: the end marker from the command's length down, then the sum
{
	int len = (cmd_fn - 1) * 40 + 20;
	for (int i = len; i > 0; i--) if (cmd[i] == 3) { uint8_t s = 0; for (int k = 0; k <= i; k++) s += cmd[k]; return s == cmd[i + 1]; }
	return 0;
}
static void request(int c, uint32_t arg, const char *name)
{
	uint8_t u[60]; ysftx_cfg_t cf; memset(&cf, 0, sizeof cf); strcpy(cf.call, "N0CALL");
	int len = ysftx_wx_req(c, arg, name, 9, u);
	memset(cmd, 0, sizeof cmd); cmd_fn = 0; fs_n = 0; on_frame = req_frame;
	fs_skip = 240;		// 1.7: a request starts with the lead-in tone too (GitHub #159)
	ysftx_wx(&cf, u, len); drain();
}

// ---- 2. a node's reply, as WiresX.cpp builds it ----
static uint8_t rep[1100];
static int reply_list(int search, int nrooms, int total, int start)
{
	memset(rep, 0, sizeof rep);
	rep[0] = 3; rep[1] = 0x5D; rep[2] = 0x46; rep[3] = 0x5F; rep[4] = 0x26;
	if (!nrooms) {		// sendSearchNotFoundReply
		memcpy(rep + 5, "0154321WAVEXNODE ", 17); memcpy(rep + 22, "100000", 6); rep[28] = 0x0D; rep[29] = 3;
		uint8_t s = 0; for (int i = 0; i < 30; i++) s += rep[i]; rep[30] = s; return 31;
	}
	memcpy(rep + 5, search ? "02" : "21", 2); memcpy(rep + 7, "54321WAVEXNODE ", 15);
	if (search) { rep[22] = '1'; sprintf((char *)rep + 23, "%02u%03u", 20u, (unsigned)total); }
	else sprintf((char *)rep + 22, "%03u%03u", 20u, (unsigned)total);
	rep[28] = 0x0D;
	int off = 29;
	for (int j = 0; j < nrooms; j++, off += 50) {
		memset(rep + off, ' ', 50); rep[off] = search ? '1' : '5';
		char t[60]; sprintf(t, "%05d", 10 + start + j); memcpy(rep + off + 1, t, 5);
		sprintf(t, "FCS00%03d        ", 100 + start + j); memcpy(rep + off + 6, t, 16);
		memcpy(rep + off + 22, "004", 3); memcpy(rep + off + 35, "ROOM DESC     ", 14); rep[off + 49] = 0x0D;
	}
	for (int i = 0; off + i < 1029; i++) rep[off + i] = (i % 50 == 49 && i) ? 0x0D : 0x20;
	off = 1029; rep[off] = 3; uint8_t s = 0; for (int i = 0; i <= off; i++) s += rep[i]; rep[off + 1] = s;
	return off + 2;
}
static int calc_ft(int length, int offset) { length -= offset; return length > 220 ? 7 : length > 180 ? 6 : length > 140 ? 5 : length > 100 ? 4 : length > 60 ? 3 : length > 20 ? 2 : 1; }
static void send_reply(int length, int lose)	// createReply; lose: the frame (counted from 1) left out, 0 none
{
	uint8_t csd[20], tmp[20]; memset(csd, ' ', 20);
	int bt = 0;
	if (length > 260) { bt = 1 + (length - 260) / 259; length += bt; }
	if (length > 20) { int blocks = (length - 20) / 40; if (length % 40) blocks++; length = blocks * 40 + 20; } else length = 20;
	fs_n = 0; on_frame = rx_frame; ysftx_test_reset();
	int ft = calc_ft(length, 0), fn = 0, bn = 0, offset = 0, count = 0;
	ysftx_test_block(0, bt); ysftx_test_frame(0, 0, ft, csd, csd); drain();
	while (offset < length) {
		const uint8_t *a = csd, *b = csd;
		if (fn == 0) ft = calc_ft(length, offset);
		else if (fn == 1) { if (bn == 0) { b = rep + offset; offset += 20; } else { tmp[0] = 0; memcpy(tmp + 1, rep + offset, 19); b = tmp; offset += 19; } }
		else { a = rep + offset; b = rep + offset + 20; offset += 40; }
		ysftx_test_block(bn, bt);
		if (++count != lose) ysftx_test_frame(1, fn, ft, a, b);
		drain();
		if (++fn >= 8) { fn = 0; bn++; }
	}
	ysftx_test_block(bn, bt); ysftx_test_frame(2, fn, ft, csd, csd); ysftx_test_frame(1, 0, 0, csd, csd); drain();	// (and one more, to flush the terminator out)
	ysftx_test_block(0, 0);
}

// ---- 2b. DX / connect-status replies (wx_reply), gateway and hardware repeater / openSPOT ----
// A software gateway sends "5D 51/41 5F 26"; a hardware repeater answers with the code + 1 and id byte 0x29 at byte 4
// (DX 0x52, status 0x42) and an 18-byte block before the node id. openSPOT uses other byte-4 ids and non-numeric node ids.
static int reply_dx(int code, int marker, int linked, int numeric)
{
	memset(rep, ' ', sizeof rep);
	int o = (marker == 0x29) ? 18 : 0;		// a hardware repeater (id 0x29) prepends 18 bytes before the node id
	rep[0] = 1; rep[1] = 0x5D; rep[2] = (uint8_t)code; rep[3] = 0x5F; rep[4] = (uint8_t)marker;
	memcpy(rep + 5 + o, numeric ? "54321" : "SPOT1", 5); memcpy(rep + 10 + o, "WAVEXNODE ", 10);
	rep[35 + o] = linked ? '3' : '2';
	if (linked) { memcpy(rep + 36 + o, "12345", 5); memcpy(rep + 41 + o, "AMERICA LINK    ", 16); }
	int end = 57 + o; rep[end] = 3;
	uint8_t s = 0; for (int i = 0; i <= end; i++) s += rep[i]; rep[end + 1] = (uint8_t)s;
	return end + 2;
}
// a hardware repeater's room list: byte 4 is not the gateway's 0x26, and one record is a node (category '3', not '5'/'1')
static int reply_list_rep(void)
{
	memset(rep, 0, sizeof rep);
	rep[0] = 3; rep[1] = 0x5D; rep[2] = 0x46; rep[3] = 0x5F; rep[4] = 0x04;	// 0x04: a repeater byte 4, not the gateway's 0x26
	memcpy(rep + 5, "21", 2); memcpy(rep + 7, "54321WAVEXNODE ", 15);
	memcpy(rep + 22, "002002", 6); rep[28] = 0x0D;				// a page of 2, a grand total of 2
	int off = 29;
	memset(rep + off, ' ', 50); rep[off] = '5'; memcpy(rep + off + 1, "10001", 5); memcpy(rep + off + 6, "ROOM ONE        ", 16); memcpy(rep + off + 22, "007", 3); memcpy(rep + off + 35, "DESC ONE      ", 14); rep[off + 49] = 0x0D; off += 50;
	memset(rep + off, ' ', 50); rep[off] = '3'; memcpy(rep + off + 1, "20002", 5); memcpy(rep + off + 6, "NODE TWO        ", 16); memcpy(rep + off + 22, "000", 3); memcpy(rep + off + 35, "DESC TWO      ", 14); rep[off + 49] = 0x0D; off += 50;
	for (int i = 0; off + i < 1029; i++) rep[off + i] = (i % 50 == 49 && i) ? 0x0D : 0x20;
	off = 1029; rep[off] = 3; uint8_t s = 0; for (int i = 0; i <= off; i++) s += rep[i]; rep[off + 1] = (uint8_t)s;
	return off + 2;
}
// an openSPOT room list (from a real capture): node "openSPOT4", total clamped to 999, records whose ids are NON-numeric
// ("***P0", "***P1") -- these must be kept as text, not dropped for failing a 5-digit test
static int reply_list_spot(void)
{
	memset(rep, 0, sizeof rep);
	rep[0] = 0x0D; rep[1] = 0x5D; rep[2] = 0x46; rep[3] = 0x5F; rep[4] = 0x26;
	memcpy(rep + 5, "20", 2); memcpy(rep + 7, "bae5fopenSPOT4 ", 15);
	memcpy(rep + 22, "020999", 6); rep[28] = 0x0D;				// a page of 20, grand total clamped to 999
	int off = 29;
	memset(rep + off, ' ', 50); rep[off] = '5'; memcpy(rep + off + 1, "***P0", 5); memcpy(rep + off + 6, "P1 W4PFI        ", 16); memcpy(rep + off + 22, "000", 3); memcpy(rep + off + 35, "              ", 14); rep[off + 49] = 0x0D; off += 50;
	memset(rep + off, ' ', 50); rep[off] = '5'; memcpy(rep + off + 1, "***P1", 5); memcpy(rep + off + 6, "P2 TGIF - ID31  ", 16); memcpy(rep + off + 22, "000", 3); memcpy(rep + off + 35, "              ", 14); rep[off + 49] = 0x0D; off += 50;
	for (int i = 0; off + i < 1029; i++) rep[off + i] = (i % 50 == 49 && i) ? 0x0D : 0x20;
	off = 1029; rep[off] = 3; uint8_t s = 0; for (int i = 0; i <= off; i++) s += rep[i]; rep[off + 1] = (uint8_t)s;
	return off + 2;
}

// ---- 3. YSFGateway's DN DTMF decoder (DTMF.cpp) ----
static const uint8_t M[] = { 0xCC, 0xCC, 0xDD, 0xDD, 0xEE, 0xEE, 0xFF, 0xFF, 0xEE, 0xEE, 0xDD, 0x99, 0x98 };
static const uint8_t SG[] = { 0x08, 0x80, 0xC9, 0x10, 0x26, 0xA0, 0xE3, 0x31, 0xE2, 0xE6, 0xD5, 0x08, 0x88 };
static const uint8_t SM[] = { 0x33, 0x33, 0x22, 0x22, 0x11, 0x11, 0x11, 0x11, 0x22, 0x66, 0x66 };
static const uint8_t K[16][11] = {
	{ 0x33, 0x11, 0x22, 0x02, 0x00, 0x00, 0x01, 0x11, 0x00, 0x04, 0x62 }, { 0x33, 0x10, 0x20, 0x20, 0x00, 0x01, 0x01, 0x10, 0x00, 0x04, 0x62 },
	{ 0x22, 0x23, 0x02, 0x02, 0x00, 0x10, 0x01, 0x01, 0x00, 0x04, 0x62 }, { 0x22, 0x22, 0x00, 0x20, 0x00, 0x11, 0x01, 0x00, 0x00, 0x04, 0x62 },
	{ 0x11, 0x11, 0x22, 0x02, 0x01, 0x00, 0x00, 0x11, 0x00, 0x06, 0x44 }, { 0x11, 0x10, 0x20, 0x20, 0x01, 0x01, 0x00, 0x10, 0x00, 0x06, 0x44 },
	{ 0x00, 0x23, 0x02, 0x02, 0x01, 0x10, 0x00, 0x01, 0x00, 0x06, 0x44 }, { 0x00, 0x22, 0x00, 0x20, 0x01, 0x11, 0x00, 0x00, 0x00, 0x06, 0x44 },
	{ 0x33, 0x11, 0x22, 0x02, 0x10, 0x00, 0x11, 0x11, 0x22, 0x60, 0x22 }, { 0x33, 0x10, 0x20, 0x20, 0x10, 0x01, 0x11, 0x10, 0x22, 0x60, 0x22 },
	{ 0x22, 0x23, 0x02, 0x02, 0x10, 0x10, 0x11, 0x01, 0x22, 0x60, 0x22 }, { 0x22, 0x22, 0x00, 0x20, 0x10, 0x11, 0x11, 0x00, 0x22, 0x60, 0x22 },
	{ 0x11, 0x11, 0x22, 0x02, 0x11, 0x00, 0x10, 0x11, 0x22, 0x62, 0x04 }, { 0x11, 0x10, 0x20, 0x20, 0x11, 0x01, 0x10, 0x10, 0x22, 0x62, 0x04 },
	{ 0x00, 0x23, 0x02, 0x02, 0x11, 0x10, 0x10, 0x01, 0x22, 0x62, 0x04 }, { 0x00, 0x22, 0x00, 0x20, 0x11, 0x11, 0x10, 0x00, 0x22, 0x62, 0x04 } };
static const char KC[] = "0123456789ABCD*#";
static int kdist(const uint8_t *a, int key)
{
	int n = 0;
	for (int i = 0; i < 13; i++) {
		uint8_t c = M[i], v = SG[i] & M[i];
		if (i != 6 && i != 7) { int s = i < 6 ? i : i - 2; c |= SM[s]; v = (uint8_t)((v & ~SM[s]) | (K[key][s] & SM[s])); }
		n += __builtin_popcount((a[i] ^ v) & c);
	}
	return n;
}
static char dt_data[16], dt_cmd[16]; static int dt_pressed, dt_rel, dt_press, dt_miss; static char dt_last = ' ';
static int dt_exact;		// slices taken as a key with every bit as the pattern
static void dt_slice(const uint8_t *a, int end)
{
	int best = 0, d1 = 999, d2 = 999;
	for (int k = 0; k < 16; k++) { int d = kdist(a, k); if (d < d1) { d2 = d1; d1 = d; best = k; } else if (d < d2) d2 = d; }
	if (!end && d1 <= 4 && d2 - d1 >= 4) {
		char c = KC[best]; dt_miss = 0; dt_exact += d1 == 0;
		if (c == dt_last) dt_press++; else { dt_last = c; dt_press = 0; }
		if (!dt_pressed && dt_press >= 3) { size_t l = strlen(dt_data); dt_data[l] = c; dt_data[l + 1] = 0; dt_rel = 0; dt_pressed = 1; }
		return;
	}
	if (!end && ++dt_miss < 2) return;
	if ((end || dt_rel >= 100) && dt_data[0]) { strcpy(dt_cmd, dt_data); dt_data[0] = 0; dt_rel = 0; }
	dt_pressed = 0; dt_rel++; dt_press = 0; dt_last = ' ';
}
static int dt_voice_frames;
static void gw_frame(const int8_t *s)
{
	uint8_t b[120];
	bytes_of(s, b);
	if (!fich(b + 5) || ysf.dt != 2) return;
	dt_voice_frames += ysf.fi == 1;
	for (int off = 5; off < 90; off += 18) dt_slice(b + 30 + off, ysf.fi == 2);
}
static const char *dtmf_heard(const char *keys)
{
	ysftx_cfg_t cf; memset(&cf, 0, sizeof cf); strcpy(cf.call, "N0CALL");
	dt_data[0] = dt_cmd[0] = 0; dt_pressed = dt_rel = dt_press = dt_miss = 0; dt_last = ' '; dt_voice_frames = 0; dt_exact = 0;
	fs_n = 0; fs_skip = 240; on_frame = gw_frame;
	ysftx_dtmf(&cf, keys);
	for (int i = 0; i < 400; i++) { ysftx_poll(); if (drain() == 2) break; }
	return dt_cmd;
}

int main(void)
{
	// 1. requests
	request(4, 1, 0);
	check("rooms from 1: 5D 66 5F, \"01001\", end and sum as WiresX.cpp checks", cmd_fn == 1 && cmd[1] == 0x5D && cmd[2] == 0x66 && cmd[3] == 0x5F && !memcmp(cmd + 5, "01001", 5) && req_valid());
	request(4, 21, 0);
	check("rooms from 21: \"01021\"", !memcmp(cmd + 5, "01021", 5) && req_valid());
	request(5, 1, "fcs");
	check("search FCS: two frames, \"11001\" and the name in capitals in 16", cmd_fn == 2 && cmd[2] == 0x66 && !memcmp(cmd + 5, "11001FCS             ", 21) && req_valid());
	request(5, 21, "repeat");
	check("name search: a search like FCS -- \"11021\" + the typed name in capitals, from page 21", cmd[2] == 0x66 && !memcmp(cmd + 5, "11021REPEAT          ", 21) && req_valid());
	request(2, 12345, 0);
	check("connect 12345 as before", cmd_fn == 1 && cmd[2] == 0x23 && !memcmp(cmd + 5, "12345", 5) && req_valid());
	{ uint8_t u[60]; check("rooms from 0 or 1000: refused", !ysftx_wx_req(4, 0, 0, 1, u) && !ysftx_wx_req(4, 1000, 0, 1, u)); }

	// 2. replies
	static ysf_wx_list_t L; ysf_wx_list = &L;
	memset(&ysf, 0, sizeof ysf);
	// The parser now APPENDS replies (a node can send several lists to one request); the UI clears the list on a fresh
	// browse, so each fresh-browse test zeroes it here first.
	L.n = L.total = L.done = 0;
	send_reply(reply_list(0, 20, 412, 0), 0);
	check("all rooms: 20 read, total 412, complete", L.n == 20 && L.total == 412 && L.done == 1);
	check("  the first: 00010 FCS00100, 4 users, its description", !strcmp(L.r[0].id, "00010") && !strcmp(L.r[0].name, "FCS00100") && L.r[0].users == 4 && !strcmp(L.r[0].desc, "ROOM DESC"));
	check("  the last, from the fourth block: 00029 FCS00119", !strcmp(L.r[19].id, "00029") && !strcmp(L.r[19].name, "FCS00119"));
	L.n = L.total = L.done = 0;
	send_reply(reply_list(1, 7, 7, 0), 0);
	check("a search: 7 of 7, complete", L.n == 7 && L.total == 7 && L.done == 1 && !strcmp(L.r[6].id, "00016"));
	L.n = L.total = L.done = 0;
	send_reply(reply_list(1, 0, 0, 0), 0);
	check("a search that finds none: complete, empty", L.n == 0 && L.total == 0 && L.done == 1);
	L.n = L.total = L.done = 0;
	send_reply(reply_list(0, 20, 412, 20), 14);
	check("a frame lost in the second block: cut short, the rooms before it kept", L.done == 2 && L.n > 0 && L.n < 20 && !strcmp(L.r[0].id, "00030"));
	// WPSD answers one request with two lists (the YSF rooms, then the XLX modules): the parser appends across replies.
	L.n = L.total = L.done = 0;
	send_reply(reply_list(0, 10, 412, 0), 0);		// burst 1: 10 rooms (00010..00019)
	check("WPSD burst 1: 10 rooms", L.n == 10 && !strcmp(L.r[0].id, "00010"));
	send_reply(reply_list_rep(), 0);			// burst 2 (NO reset): 2 more rooms (10001, 20002) accumulate
	check("WPSD burst 2 accumulates, does not overwrite", L.n == 12 && !strcmp(L.r[0].id, "00010") && !strcmp(L.r[11].id, "20002"));
	send_reply(reply_list_rep(), 0);			// the same burst again: deduped, no growth
	check("a resent list is deduped (no growth)", L.n == 12);
	L.n = L.total = L.done = 0; ysf_wx_list = 0;
	send_reply(reply_list(0, 20, 412, 0), 0);
	check("no list wanted: nothing read", L.n == 0);
	ysf_wx_list = &L;

	// 2b. DX / connect-status replies
	memset(&ysf, 0, sizeof ysf);
	send_reply(reply_dx(0x41, 0x26, 1, 1), 0);
	check("status gateway, linked: node 54321, room 12345 AMERICA LINK", ysf.wx_node_id == 54321 && ysf.wx_status == 3 && ysf.wx_room == 12345 && !strcmp(ysf.wx_name, "AMERICA LINK") && ysf.wx_cmd == 2);
	memset(&ysf, 0, sizeof ysf);
	send_reply(reply_dx(0x52, 0x29, 1, 1), 0);
	check("DX hardware repeater (0x52, id 0x29, +18B prefix): same fields through the offset, cmd DX", ysf.wx_node_id == 54321 && ysf.wx_status == 3 && ysf.wx_room == 12345 && !strcmp(ysf.wx_name, "AMERICA LINK") && ysf.wx_cmd == 1);
	memset(&ysf, 0, sizeof ysf);
	send_reply(reply_dx(0x42, 0x29, 0, 1), 0);
	check("status hardware repeater (0x42): not linked, status from byte 35", ysf.wx_node_id == 54321 && ysf.wx_status == 2 && ysf.wx_cmd == 2);
	memset(&ysf, 0, sizeof ysf);
	send_reply(reply_dx(0x41, 0x25, 0, 0), 0);
	check("openSPOT (byte 4 = 0x25, non-numeric id): accepted, id 0, node name shown", ysf.wx_node_id == 0 && !strcmp(ysf.wx_node, "WAVEXNODE") && ysf.wx_status == 2);
	memset(&ysf, 0, sizeof ysf);
	{ int n = reply_dx(0x41, 0x26, 1, 1); rep[n - 1] ^= 0xFF;	// a valid gateway status reply, then corrupt ONLY its checksum
	  send_reply(n, 0); }
	check("a status reply with a bad checksum is rejected (nothing published)", ysf.wx_seq == 0 && ysf.wx_status == 0 && ysf.wx_room == 0 && ysf.wx_node_id == 0);
	L.n = 0; L.done = 0; ysf_wx_list = &L; memset(&ysf, 0, sizeof ysf);
	send_reply(reply_list_rep(), 0);
	check("repeater list (byte 4 != 0x26): triggers and reads both rooms", L.n == 2 && L.total == 2 && L.done == 1);
	check("  the category-'3' node record is kept too (room 10001, node 20002)", !strcmp(L.r[0].id, "10001") && !strcmp(L.r[1].id, "20002"));
	L.n = 0; L.done = 0; ysf_wx_list = &L; memset(&ysf, 0, sizeof ysf);
	send_reply(reply_list_spot(), 0);
	check("openSPOT list: non-numeric ids kept as text (***P0 'P1 W4PFI', ***P1 'P2 TGIF - ID31')", L.n == 2 && !strcmp(L.r[0].id, "***P0") && !strcmp(L.r[0].name, "P1 W4PFI") && !strcmp(L.r[1].id, "***P1") && !strcmp(L.r[1].name, "P2 TGIF - ID31"));
	{ uint8_t u[20]; ysftx_wx_connect_id("***P0", 7, u);	// connect echoes the exact id at byte 5
	  check("connect by exact id: 5D 23 5F then \"***P0\", ETX + sum", u[1] == 0x5D && u[2] == 0x23 && u[3] == 0x5F && !memcmp(u + 5, "***P0", 5) && u[10] == 3); }

	// 3. DTMF
	check("A290: YSFGateway reads \"A290\" (FCS00290)", !strcmp(dtmf_heard("A290"), "A290"));
	printf("     (%d voice frames, %d key slices exactly as the pattern)\n", dt_voice_frames, dt_exact);
	check("  every key slice exactly as YSFGateway's pattern", dt_exact == 4 * 10);
	check("#12345: a room by its ID", !strcmp(dtmf_heard("#12345"), "#12345"));
	check("#: unlink", !strcmp(dtmf_heard("#"), "#"));
	check("A100 / A599: the first and last FCS server", !strcmp(dtmf_heard("A100"), "A100") && !strcmp(dtmf_heard("A599"), "A599"));
	check("every key 0-9 A-D * #", !strcmp(dtmf_heard("0123456"), "0123456") && !strcmp(dtmf_heard("789ABCD"), "789ABCD") && !strcmp(dtmf_heard("*#*"), "*#*"));
	printf(fails ? "wiresx_test: %d of %d failed\n" : "wiresx_test: all %d passed\n", fails ? fails : checks, checks);
	return fails != 0;
}
