// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Yaesu System Fusion (C4FM) receive: DN (V/D mode 2, AMBE+2 through the codec) and VW (full-rate IMBE
// through the P25 vocoder). Format facts (Yaesu "Amateur Radio Digital Standards" 1.02, as MMDVMHost and
// DM32-nxdn-p25 implement them):
//  - 480 symbols / 100 ms at 4800 symbols/s: sync D471C9634D (20 symbols), FICH (200 bits), payload 5 x 144 bits.
//  - FICH: interleaved (100 pairs, position 40 (i mod 5) + 2 (i div 5)), K=5 rate 1/2 (G1 1+D3+D4, G2 1+D+D2+D4),
//    4 Golay (24,12) words, 6 bytes with a CRC-16 (CCITT, inverted).
//  - DCH (callsigns): whitened PN(9,5) seed 0x1C9, CRC-16 over the whitened bytes, convolution, interleave
//    (9 x 20 for DCH1, 5 x 20 for DCH2). Header: two DCH1 (9 + 9 bytes a block): destination + source.
//    DN: a DCH2 (5 bytes a block); frame 0 the destination, frame 1 the source.
//  - DN voice: 13 bytes a block after the DCH2: interleaved 26 x 4, whitened; the first 27 parameters three times,
//    then 22 once.
//  - VW voice: 18 bytes a block, the IMBE code words (P25's 144 bits) under a fixed interleave.
#include "conceal.h"
#include "ysf.h"
#include "fsk4.h"
#include "ambe.h"
#include "codec.h"
#include "voice.h"
#include "imbe/imbe_state.h"
#include "mini.h"
#include "ysf_gps.h"

ysf_state_t ysf;

static const int8_t sync[20] = { -3, 3, 3, 1, 3, -3, 1, 3, -3, 1, -1, 3, 3, -1, 1, -3, 3, 1, -3, 3 };	// D471C9634D
static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }
static int gb(const uint8_t *p, unsigned i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static void pb(uint8_t *p, unsigned i, int b) { if (b) p[i >> 3] |= (uint8_t)(0x80u >> (i & 7)); else p[i >> 3] &= (uint8_t)~(0x80u >> (i & 7)); }

static uint16_t crc16(const uint8_t *d, int n)
{
	uint16_t c = 0;
	for (int i = 0; i < n; i++) { c ^= (uint16_t)(d[i] << 8); for (int k = 0; k < 8; k++) c = (uint16_t)(c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1); }
	return (uint16_t)~c;
}
static void whitening(uint8_t out[20])		// PN(9,5) from 0x1C9: shift right, output bit 0, feedback bit 0 ^ bit 4
{
	uint16_t r = 0x1C9;
	for (int i = 0; i < 160; i++) {
		int o = r & 1;
		r = (uint16_t)((r >> 1) | (((r ^ (r >> 4)) & 1) << 8));
		pb(out, (unsigned)i, o);
	}
}

// ---- Viterbi, K = 5, hard decisions (16 states) ----
static uint8_t par5(unsigned x) { x &= 0x1F; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1; return x & 1; }
static int viterbi(const uint8_t *in, uint16_t (*pos)(int), int pairs, uint8_t *out, int nbits)
{
	static uint32_t surv[180];
	uint16_t m[16], nm[16];
	for (int s = 0; s < 16; s++) m[s] = s ? 0x3FFF : 0;
	for (int i = 0; i < pairs; i++) {
		int n = pos(i), r0 = gb(in, (unsigned)n), r1 = gb(in, (unsigned)n + 1);
		uint32_t sv = 0;
		for (int s = 0; s < 16; s++) {
			uint16_t best = 0xFFFF; int pick = 0;
			for (int h = 0; h < 2; h++) {
				int ps = (s >> 1) | (h << 3);
				unsigned reg = (unsigned)(ps << 1 | (s & 1)) & 0x1F;
				int g1 = par5(reg & 0x19), g2 = par5(reg & 0x17);
				uint16_t d = (uint16_t)(m[ps] + (g1 != r0) + (g2 != r1));
				if (d < best) { best = d; pick = h; }
			}
			nm[s] = best;
			if (pick) sv |= 1u << s;
		}
		for (int s = 0; s < 16; s++) m[s] = nm[s];
		surv[i] = sv;
	}
	int s = 0;
	for (int i = pairs - 1; i >= 0; i--) {
		if (i < nbits) pb(out, (unsigned)i, s & 1);
		int h = (surv[i] >> s) & 1;
		s = (s >> 1) | (h << 3);
	}
	return m[0];
}
static uint16_t pos5(int i) { return (uint16_t)(40 * (i % 5) + 2 * (i / 5)); }
static uint16_t pos9(int i) { return (uint16_t)(40 * (i % 9) + 2 * (i / 9)); }

static uint32_t par23(uint32_t d) { uint32_t r = (d & 0xFFF) << 11; for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11); return r & 0x7FF; }
static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static int golay24(uint32_t cw, uint32_t *d)	// up to three errors; 0 if not correctable
{
	uint32_t data = (cw >> 12) & 0xFFF, syn = ((cw >> 1) & 0x7FF) ^ par23(data);
	if (ones(syn) <= 3) { *d = data; return 1; }
	for (int i = 0; i < 12; i++) { uint32_t s = syn ^ par23(1u << i); if (ones(s) <= 2) { *d = data ^ (1u << i); return 1; } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) { uint32_t s = syn ^ par23(1u << i) ^ par23(1u << j); if (ones(s) <= 1) { *d = data ^ (1u << i) ^ (1u << j); return 1; } }
	for (int i = 0; i < 12; i++) for (int j = i + 1; j < 12; j++) for (int k = j + 1; k < 12; k++)
		if (!(syn ^ par23(1u << i) ^ par23(1u << j) ^ par23(1u << k))) { *d = data ^ (1u << i) ^ (1u << j) ^ (1u << k); return 1; }
	return 0;
}

static int fich(const uint8_t *in)
{
	uint8_t o[13] = { 0 };
	viterbi(in, pos5, 100, o, 96);
	uint32_t b[4];
	for (int w = 0; w < 4; w++) {
		uint32_t v = (uint32_t)o[3 * w] << 16 | (uint32_t)o[3 * w + 1] << 8 | o[3 * w + 2];
		if (!golay24(v, &b[w])) return 0;
	}
	uint8_t f[6] = { (uint8_t)(b[0] >> 4), (uint8_t)(b[0] << 4 | b[1] >> 8), (uint8_t)b[1], (uint8_t)(b[2] >> 4), (uint8_t)(b[2] << 4 | b[3] >> 8), (uint8_t)b[3] };
	uint16_t c = crc16(f, 4);
	if (f[4] != (uint8_t)(c >> 8) || f[5] != (uint8_t)c) return 0;
	ysf.fi = f[0] >> 6; ysf.fn = (f[1] >> 3) & 7; ysf.ft = f[1] & 7; ysf.dt = f[2] & 3; ysf.dgid = f[3] & 0x7F; ysf.bn = f[0] & 3; ysf.bt = f[1] >> 6;
	return 1;
}
static int dch(const uint8_t *in, int len, int nine, uint8_t *data)
{
	uint8_t o[23] = { 0 };
	viterbi(in, nine ? pos9 : pos5, nine ? 180 : 100, o, (len + 2) * 8);
	uint16_t c = crc16(o, len);
	if (o[len] != (uint8_t)(c >> 8) || o[len + 1] != (uint8_t)c) return 0;
	uint8_t w[20]; whitening(w);
	for (int i = 0; i < len; i++) data[i] = o[i] ^ w[i];
	return 1;
}
static void wx_frame(const uint8_t *pl);
static void wl_end(int how);
static void callsign(char *dst, const uint8_t *src)
{
	int n = 0;
	for (int i = 0; i < 10; i++) { char ch = (char)src[i]; dst[n++] = ch >= 32 && ch < 127 ? ch : ' '; }
	while (n && dst[n - 1] == ' ') n--;
	dst[n] = 0;
}

// ---- voice queues: DN as DMR AMBE frames (codec), VW as IMBE parameter vectors (P25's vocoder) ----
#define NQ 20
static uint8_t aq[NQ][9]; static volatile uint32_t aq_h, aq_t;
static int16_t iq[NQ][8]; static volatile uint32_t iq_h, iq_t;

static void dn_voice(const uint8_t *field)
{
	uint8_t vch[13] = { 0 }, w[20], params[49];
	for (unsigned i = 0; i < 104; i++) pb(vch, i, gb(field, 4 * (i % 26) + i / 26));
	whitening(w);
	for (int i = 0; i < 13; i++) vch[i] ^= w[i];
	for (int k = 0; k < 27; k++) params[k] = (uint8_t)(gb(vch, (unsigned)(3 * k)) + gb(vch, (unsigned)(3 * k + 1)) + gb(vch, (unsigned)(3 * k + 2)) >= 2);
	for (int k = 27; k < 49; k++) params[k] = (uint8_t)gb(vch, (unsigned)(k + 54));
	if (aq_h - aq_t >= NQ) return;
	ambe_encode(params, aq[aq_h % NQ]);
	WX_SYNC(); aq_h++;
	ysf.voice++;
}
static const uint8_t vw_il[144] = {
	0, 7, 12, 19, 24, 31, 36, 43, 48, 55, 60, 67, 72, 79, 84, 91, 96, 103, 108, 115, 120, 127, 132, 139,
	1, 6, 13, 18, 25, 30, 37, 42, 49, 54, 61, 66, 73, 78, 85, 90, 97, 102, 109, 114, 121, 126, 133, 138,
	2, 9, 14, 21, 26, 33, 38, 45, 50, 57, 62, 69, 74, 81, 86, 93, 98, 105, 110, 117, 122, 129, 134, 141,
	3, 8, 15, 20, 27, 32, 39, 44, 51, 56, 63, 68, 75, 80, 87, 92, 99, 104, 111, 116, 123, 128, 135, 140,
	4, 11, 16, 23, 28, 35, 40, 47, 52, 59, 64, 71, 76, 83, 88, 95, 100, 107, 112, 119, 124, 131, 136, 143,
	5, 10, 17, 22, 29, 34, 41, 46, 53, 58, 65, 70, 77, 82, 89, 94, 101, 106, 113, 118, 125, 130, 137, 142,
};
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0);	// p25.c: one IMBE code word (144 bits, in order) to u0..u7; the errors
static uint8_t iq_e0[NQ], iq_et[NQ];
static conceal_t ysf_cv, ysf_ca;	// 1.4: frame repeat and mute (conceal.c), VW and DN
static void vw_voice(const uint8_t *field)
{
	static uint8_t cw[144];
	for (int k = 0; k < 144; k++) cw[k] = (uint8_t)gb(field, vw_il[k]);
	if (iq_h - iq_t >= NQ) return;
	{ int e0 = 0, et = p25_codeword_vector(cw, iq[iq_h % NQ], &e0); iq_e0[iq_h % NQ] = (uint8_t)e0; iq_et[iq_h % NQ] = (uint8_t)et; }
	WX_SYNC(); iq_h++;
	ysf.voice++;
}

// ---- EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the GPS position of a Yaesu radio (as its GM and YSFGateway read
// it): V/D mode 2's DCH2 in frames 6 and 7 (10 bytes each), V/D mode 1's DCH1 in frames 3 to FT (20 bytes each); read
// when the superframe's last frame came with every one of them ----
static uint8_t gp_buf[100], gp_have;
static void gps_piece(int vd1, const uint8_t *d)
{
	int fn = ysf.fn, first = vd1 ? 3 : 6, size = vd1 ? 20 : 10;
	if (fn < first || (fn - first + 1) * size > (int)sizeof gp_buf) return;
	if (fn == first) gp_have = 0;
	memcpy(gp_buf + (fn - first) * size, d, (size_t)size);
	gp_have |= (uint8_t)(1u << (fn - first));
	if (fn != ysf.ft || gp_have != (uint8_t)((1u << (fn - first + 1)) - 1)) return;
	gp_have = 0;
	int32_t la, lo; const char *r;
	if (ysf_gps_decode(gp_buf, (fn - first + 1) * size, &la, &lo, &r)) { ysf.gps_lat = la; ysf.gps_lon = lo; ysf.gps_radio = r; ysf.gps_seq++; }
}
static void frame(const int8_t *s, int n)
{
	static uint8_t b[120];
	memset(b, 0, sizeof b);
	for (int k = 0; k < 480 && k < n; k++) b[k >> 2] |= (uint8_t)(dibit(s[k]) << (6 - 2 * (k & 3)));
	ysf.frames++;
	if (!fich(b + 5)) { ysf.bad++; return; }
	const uint8_t *pl = b + 30;
	if (ysf.fi == 0 || ysf.fi == 2) {		// header / terminator: CSD1 (destination, source) in the first DCH1
		uint8_t c1[45] = { 0 }, d[20];
		for (int i = 0; i < 5; i++) memcpy(c1 + 9 * i, pl + 18 * i, 9);
		if (dch(c1, 20, 1, d)) { callsign(ysf.dst, d); callsign(ysf.src, d + 10); ysf.ids++; }
		ysf.active = ysf.fi == 0;
		if (ysf.fi == 2) wl_end(2);		// EA7JRS: a rooms' list still arriving: cut short
		return;
	}
	if (ysf.fi != 1) return;
	if (ysf.dt == 1) { wx_frame(pl); return; }	// Data FR: a WIRES-X reply
	ysf.active = 1;
	if (ysf.dt == 2) {				// DN: DCH2 pieces, then the voice
		uint8_t c2[25], d[10];
		for (int i = 0; i < 5; i++) memcpy(c2 + 5 * i, pl + 18 * i, 5);
		if (dch(c2, 10, 0, d)) {
			if (ysf.fn == 0) callsign(ysf.dst, d);
			else if (ysf.fn == 1) { callsign(ysf.src, d); ysf.ids++; }
			else gps_piece(0, d);			// (EA7JRS: frames 6 and 7: the GPS)
		}
		for (int i = 0; i < 5; i++) dn_voice(pl + 18 * i + 5);
	} else if (ysf.dt == 0) {			// V/D mode 1 (EA7JRS): only the data, frames 3 on (the GPS); its voice is not decoded
		uint8_t c1[45], d[20];
		for (int i = 0; i < 5; i++) memcpy(c1 + 9 * i, pl + 18 * i, 9);
		if (ysf.fn >= 3 && dch(c1, 20, 1, d)) gps_piece(1, d);
	} else if (ysf.dt == 3) {			// VW: full-rate IMBE (the first frame has a sub-header in blocks 0-2)
		int first = (ysf.fn == 0 && ysf.ft == 1) ? 3 : 0;
		for (int i = first; i < 5; i++) vw_voice(pl + 18 * i);
	}
}

// WIRES-X replies (layout as YSFGateway's WiresX.cpp writes them, and DM32-nxdn-p25 reads them): Data FR frames
// FN 1..FT; frame 1's DCH2 and both DCHs of the frames after it are the data; "5D 51/41 5F 26", node ID (5 digits),
// node name (10), ..., status digit at 35; linked: room ID at 36, its name at 41; ETX 03 then a checksum
static uint8_t wx_buf[260]; static int wx_next, wx_count;
static int wx_id(const uint8_t *in, uint32_t *o) { uint32_t v = 0; for (int i = 0; i < 5; i++) { if (in[i] < '0' || in[i] > '9') return 0; v = v * 10 + (uint32_t)(in[i] - '0'); } *o = v; return 1; }
static void wx_text(char *o, const uint8_t *in, int n) { while (n && in[n - 1] == ' ') n--; for (int i = 0; i < n; i++) o[i] = in[i] >= ' ' && in[i] <= '~' ? (char)in[i] : '?'; o[n] = 0; }
static void wx_reply(const uint8_t *d, int len)		// DX / connect-disconnect status: this node and the room it is linked to
{
	// Response code at byte 2: a software gateway sends 0x51 (DX) / 0x41 (connect status); a hardware repeater answers with
	// the code + 1 and marks itself with id byte 0x29 at byte 4 (DX 0x52, status 0x42), prepending an 18-byte block before
	// the node id. Every field is then read through that offset. The room-list reply (code 0x46) is handled by wl_frame.
	if (d[1] != 0x5D || d[3] != 0x5F || (d[2] != 0x51 && d[2] != 0x52 && d[2] != 0x41 && d[2] != 0x42)) return;
	int o = (d[4] == 0x29) ? 18 : 0;
	if (len < 36 + o) return;
	// A dropped frame leaves 0x00 holes in the reassembled reply; the id, name and status byte (through 35) are always
	// populated, so a 0x00 there means a partly decoded reply -- reject rather than publish a false status. (Fields past 35
	// are left 0x00 by some repeaters when not linked, so they are excluded; a partial reply also fails the linked test.)
	for (int i = 5 + o; i <= 35 + o; i++) if (d[i] == 0) return;
	int end = -1;
	for (int e = len - 2; e >= 36 + o; e--) { uint8_t s = 0; for (int i = 0; i <= e; i++) s += d[i]; if (d[e] == 3 && s == d[e + 1]) { end = e; break; } }
	if (end < 36 + o) return;	// no valid ETX + checksum found: a corrupted reply -- do not overwrite the shown status
	ysf.wx_cmd = (d[2] == 0x51 || d[2] == 0x52) ? 1 : 2;
	if (!wx_id(d + 5 + o, &ysf.wx_node_id)) ysf.wx_node_id = 0;	// a non-numeric node id (openSPOT): 0, and the UI shows the name
	wx_text(ysf.wx_node, d + 10 + o, 10);
	ysf.wx_room = 0; ysf.wx_name[0] = 0;
	// Linked when the linked-room name field (byte 41) is printable: nodes fill it only when linked, and the status byte at
	// 35 is not reliable across all nodes. The reflector number at 36 may be non-numeric (left 0 then).
	int linked = end >= 57 + o && d[41 + o] > ' ' && d[41 + o] <= '~';
	if (linked) { ysf.wx_status = 3; wx_id(d + 36 + o, &ysf.wx_room); wx_text(ysf.wx_name, d + 41 + o, 16); }
	else ysf.wx_status = (d[35 + o] >= '0' && d[35 + o] <= '3') ? (uint8_t)(d[35 + o] - '0') : 2;
	ysf.wx_seq++;
}
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the rooms' list, "5D 46 5F 26" (YSFGateway's sendAllReply and
// sendSearchReply): 29 bytes of heading (the total at 25-27), then a room every 50 bytes ('5' or '1', ID at 1-5, name
// at 6-21, users at 22-24, description at 35-48), padded to 1029, ETX, the sum. Over several blocks of up to eight
// frames: frame 1 of a block after the first gives 19 bytes (its first is a 0 put in). Read as it comes, one room at
// a time, so no buffer of a kilobyte is needed; a frame missed ends it (done 2)
ysf_wx_list_t *ysf_wx_list;
static int wl_on, wl_pos, wl_bn, wl_fn, wl_etx; static uint8_t wl_sum;	// wl_on: a list arriving (wl_pos the byte)
static void wl_end(int how) { if (wl_on && ysf_wx_list) { ysf_wx_list->done = (uint8_t)how; ysf_wx_list->seq++; } wl_on = 0; }
static void wl_room(ysf_wx_list_t *L)
{
	const uint8_t *e = L->raw;
	// Each record opens with a category digit: gateways use '5'/'1', a hardware repeater also '3' for a node, etc. Accept any
	// digit. The 5-char id follows; keep it as TEXT -- gateways use a numeric room number, but openSPOT and cross-mode nodes
	// use non-numeric ids (e.g. "***P0") that must be kept verbatim to list them and to connect by echoing the exact id.
	if (e[0] < '0' || e[0] > '9' || L->n >= (int)(sizeof L->r / sizeof L->r[0])) return;
	char id[6];
	for (int i = 0; i < 5; i++) { if (e[1 + i] < ' ' || e[1 + i] > '~') return; id[i] = (char)e[1 + i]; }	// a non-printable id byte: a half-decoded record
	id[5] = 0;
	// Skip a room already held: a node may resend a page (openSPOT ignores the start index), and a multi-list node (WPSD)
	// can repeat an entry across its room and module lists; dedup keeps the browsed list from growing with repeats.
	for (int j = 0; j < L->n; j++) { int same = 1; for (int i = 0; i < 6; i++) if (L->r[j].id[i] != id[i]) { same = 0; break; } if (same) return; }
	ysf_wx_room_t *r = &L->r[L->n];
	for (int i = 0; i < 6; i++) r->id[i] = id[i];
	wx_text(r->name, e + 6, 16); wx_text(r->desc, e + 35, 14);
	r->users = 0; for (int i = 22; i < 25; i++) if (e[i] >= '0' && e[i] <= '9') r->users = (uint8_t)(r->users * 10 + e[i] - '0');
	L->n++; L->seq++;
}
static void wl_bytes(const uint8_t *d, int n)
{
	ysf_wx_list_t *L = ysf_wx_list;
	for (int i = 0; i < n && wl_on; i++) {
		uint8_t b = d[i];
		if (!L || wl_pos > 1100) { wl_end(2); return; }
		if (wl_etx) { wl_end(b == wl_sum ? 1 : 2); return; }
		if (wl_pos < 29) {
			if (wl_pos >= 25 && wl_pos <= 27) L->total = (uint16_t)(L->total * 10 + (b >= '0' && b <= '9' ? b - '0' : 0));
			else if (wl_pos == 28 && b != 0x0D) { wl_end(2); return; }	// the header ends with a CR at byte 28; otherwise the reply is garbled
		}
		else {
			int at = (wl_pos - 29) % 50;
			if (at == 0 && b == 3) wl_etx = 1;
			else { L->raw[at] = b; if (at == 49) wl_room(L); }
		}
		wl_sum = (uint8_t)(wl_sum + b); wl_pos++;
	}
}
static void wl_frame(int ok1, int ok2, const uint8_t *d1, const uint8_t *d2)
{
	if (ysf.fn == 1 && ysf.bn == 0) {
		wl_on = 0;
		// "5D 46 5F" marks a room-list / search reply. Byte 4 is an implementation-specific id (0x26 software gateway, other
		// values on a hardware repeater), so it is not gated on here; the header CR at byte 28 and the trailing checksum validate.
		if (!ok2 || !ysf_wx_list || d2[1] != 0x5D || d2[2] != 0x46 || d2[3] != 0x5F) return;
		// Do NOT clear the list here: a node (e.g. WPSD) answers one request with several ALL replies -- the YSF rooms, then
		// the XLX reflector's modules -- and each must be appended to the last, not overwrite it. A fresh browse clears the
		// list in the UI (wiresx_ask, first page). done returns to 0 while a burst is arriving; records are deduped in wl_room.
		ysf_wx_list->done = 0; ysf_wx_list->seq++;
		wl_on = 1; wl_pos = 0; wl_sum = 0; wl_etx = 0; wl_bn = 0;
	} else if (!wl_on) return;
	else if (ysf.bn != wl_bn || ysf.fn != wl_fn || !ok2 || (ysf.fn > 1 && !ok1)) { wl_end(2); return; }
	if (ysf.fn == 1) wl_bytes(ysf.bn ? d2 + 1 : d2, ysf.bn ? 19 : 20);
	else { wl_bytes(d1, 20); wl_bytes(d2, 20); }
	if (ysf.fn >= ysf.ft) { wl_bn++; wl_fn = 1; } else wl_fn = ysf.fn + 1;
	if (wl_on && wl_bn > ysf.bt) wl_end(2);	// the last block over and no end seen
}
static void wx_frame(const uint8_t *pl)
{
	if (ysf.fn == 0) return;
	uint8_t c1[45], c2[45], d1[20], d2[20];
	for (int i = 0; i < 5; i++) { memcpy(c1 + 9 * i, pl + 18 * i, 9); memcpy(c2 + 9 * i, pl + 18 * i + 9, 9); }
	int ok1 = dch(c1, 20, 1, d1), ok2 = dch(c2, 20, 1, d2);
	wl_frame(ok1, ok2, d1, d2);			// EA7JRS: a rooms' list
	if (ysf.ft < 2 || ysf.fn > ysf.ft || ysf.bn) { wx_next = 0; return; }
	if (ysf.fn == 1) { if (!ok2) { wx_next = 0; return; } wx_count = ysf.ft; wx_next = 2; memcpy(wx_buf, d2, 20); return; }
	if (ysf.fn != wx_next || ysf.ft != wx_count || !ok1 || !ok2) { wx_next = 0; return; }
	int at = (2 * ysf.fn - 3) * 20;
	if (at + 40 > (int)sizeof wx_buf) { wx_next = 0; return; }
	memcpy(wx_buf + at, d1, 20); memcpy(wx_buf + at + 20, d2, 20);
	wx_next++;
	if (ysf.fn == ysf.ft) { wx_next = 0; wx_reply(wx_buf, at + 40); }
}
static const fsk4_cfg_t cfg = { 5, sync, 20, 480, frame, 0, 0, 0, 0, 0 };
void ysf_start(void) { memset(&ysf, 0, sizeof ysf); aq_h = aq_t = iq_h = iq_t = 0; conceal_reset(&ysf_cv); conceal_reset(&ysf_ca); imbe_init(); fsk4_start(&cfg); }
void ysf_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void ysf_poll(void)
{
	for (int k = 0; k < 2 && voice_room(); k++) {
		static int16_t pcm[160];
		if (voice_gated() && (aq_h != aq_t || iq_h != iq_t)) { if (aq_h != aq_t) aq_t++; else iq_t++; WX_SYNC(); continue; }	// 1.7: another DG-ID
		if (aq_h != aq_t) {
			static uint8_t bits[49];
			int e0 = 0, r = ambe_decode_e0(aq[aq_t % NQ], bits, &e0);
			if (conceal_ambe(&ysf_ca, bits, r, e0) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else codec_decode(bits, pcm);
			voice_out(pcm);
			WX_SYNC(); aq_t++;
		} else if (iq_h != iq_t) {
			int16_t *f = iq[iq_t % NQ];
			if (conceal_imbe(&ysf_cv, f, iq_e0[iq_t % NQ], iq_et[iq_t % NQ]) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else imbe_decode(f, pcm);
			voice_out(pcm);
			WX_SYNC(); iq_t++;
		} else break;
	}
	voice_idle_check();
	if (!fsk4_locked()) ysf.active = 0;
}
