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
	ysf.fi = f[0] >> 6; ysf.fn = (f[1] >> 3) & 7; ysf.ft = f[1] & 7; ysf.dt = f[2] & 3; ysf.dgid = f[3] & 0x7F;
	ysf.bn = f[0] & 3; ysf.bt = (f[1] >> 6) & 3;	// block number / total: WIRES-X data longer than one block (the room list)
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
static void wx_term(void);
static void wx_begin(void);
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
		if (ysf.fi == 0 && ysf.dt == 1) wx_begin();	// a WIRES-X reply starts (header sent 3x: a reliable trigger)
		if (ysf.fi == 2 && ysf.dt == 1) wx_term();	// a WIRES-X reply ends: dispatch whatever we have assembled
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
		}
		for (int i = 0; i < 5; i++) dn_voice(pl + 18 * i + 5);
	} else if (ysf.dt == 3) {			// VW: full-rate IMBE (the first frame has a sub-header in blocks 0-2)
		int first = (ysf.fn == 0 && ysf.ft == 1) ? 3 : 0;
		for (int i = first; i < 5; i++) vw_voice(pl + 18 * i);
	}
}

// WIRES-X replies (layout as YSFGateway's WiresX.cpp writes them, and DM32-nxdn-p25 reads them): Data FR frames
// FN 1..FT; frame 1's DCH2 and both DCHs of the frames after it are the data; "5D 51/41 5F 26", node ID (5 digits),
// node name (10), ..., status digit at 35; linked: room ID at 36, its name at 41; ETX 03 then a checksum
#define WX_BLK 260			// bytes one block (FN 1..FT=7) carries; the room list spans up to four of them
static uint8_t wx_buf[4 * WX_BLK]; static int wx_max, wx_active;
static int wx_id(const uint8_t *in, uint32_t *o) { uint32_t v = 0; for (int i = 0; i < 5; i++) { if (in[i] < '0' || in[i] > '9') return 0; v = v * 10 + (uint32_t)(in[i] - '0'); } *o = v; return 1; }
static void wx_text(char *o, const uint8_t *in, int n) { while (n && in[n - 1] == ' ') n--; for (int i = 0; i < n; i++) o[i] = in[i] >= ' ' && in[i] <= '~' ? (char)in[i] : '?'; o[n] = 0; }
static void wx_reply(const uint8_t *d, int len)		// DX / connect status: this node and the one room it is linked to
{
	// Hardware-repeater replies (marked by id byte 0x29: DX 0x52, connect/disconnect status 0x42) prepend an 18-byte block
	// before the node id; the rest of the layout is identical, so every field is read through this offset. Software gateways
	// (id 0x26: 0x51 DX, 0x41 connect) use 0.
	int o = (d[4] == 0x29) ? 18 : 0;
	if (len < 36 + o) return;
	// A dropped frame leaves 0x00 holes in the reassembled reply. The node id, name and status byte (through byte 35) are
	// always populated, so a 0x00 there means the reply was only partly decoded -- reject it rather than publish a false
	// status. (The reflector fields past byte 35 are intentionally left 0x00 by some repeaters when not linked, so they
	// are not part of this check; a partial reply also fails the linked test below, which needs a printable name field.)
	for (int i = 5 + o; i <= 35 + o; i++) if (d[i] == 0) return;
	int end = len - 2;	// the node's end-of-data marker (0x03 + checksum), or the payload length if it is framed oddly
	for (int e = len - 2; e >= 36 + o; e--) { uint8_t s = 0; for (int i = 0; i <= e; i++) s += d[i]; if (d[e] == 3 && s == d[e + 1]) { end = e; break; } }
	ysf.wx_cmd = (d[2] == 0x51 || d[2] == 0x52) ? 1 : 2;
	if (!wx_id(d + 5 + o, &ysf.wx_node_id)) ysf.wx_node_id = 0;	// node id may be non-numeric: then 0, and the UI shows the name
	wx_text(ysf.wx_node, d + 10 + o, 10);
	ysf.wx_room = 0; ysf.wx_name[0] = 0;
	// Linked when the linked-room name field (byte 41) is non-blank: nodes fill it only when linked, and the status byte
	// at 35 is unreliable (not all nodes use the 0..3 convention). The reflector number at byte 36 may be non-numeric.
	int linked = end >= 57 + o && d[41 + o] > ' ' && d[41 + o] <= '~';
	if (linked) {
		ysf.wx_status = 3;
		wx_id(d + 36 + o, &ysf.wx_room);
		wx_text(ysf.wx_name, d + 41 + o, 16);
	} else {
		ysf.wx_status = (d[35 + o] >= '0' && d[35 + o] <= '3') ? (uint8_t)(d[35 + o] - '0') : 2;
	}
	ysf.wx_seq++;
	ysf.wx_stat_seq++;	// survives a decoder restart, so a pending connect detects this reply even after the TX reset wx_seq to 0
}
// ALL / search reply: a 2-byte message type, node id (5) at byte 7, node name (10) at 12, a 3-digit grand total at 25, a CR
// at 28, then 50-byte records: a category digit, id (5), name (16), user count (3), 10 blank, description (14), CR. Browsed
// 20 at a time, so records are appended across pages. Ids are kept as text, since some nodes use names rather than numbers.
static void wx_reply_all(const uint8_t *d, int len)
{
	// Unlike the DX/status replies, the list/search reply carries no 18-byte prefix on any node: the node id sits at byte 7,
	// the 3-digit grand total at 25-27 and the CR that ends the header at 28, for software gateways and hardware repeaters
	// alike (see YSFGateway sendAllReply/sendSearchReply). Only the 2-byte message type at 5-6 differs between them
	// ("21"/"02" for a gateway, other values for a repeater), so we don't gate on it -- dispatch already matched the ALL
	// response code, and the numeric total plus the per-record checks below are the real validation.
	if (len < 29 || d[28] != 0x0D) return;
	uint32_t total = 0;
	for (int i = 25; i < 28; i++) { if (d[i] < '0' || d[i] > '9') return; total = total * 10 + (uint32_t)(d[i] - '0'); }
	ysf.wx_total = (uint16_t)(total > 0xFFFF ? 0xFFFF : total);
	// Each 50-byte record opens with a category digit (gateways use '5'/'1'; repeaters also use '3' for a node, etc.), then a
	// 5-char id. Accept any digit so node entries aren't dropped; the space padding after the last record ends the loop.
	for (int off = 29; off + 50 <= len && d[off] >= '0' && d[off] <= '9' && ysf.wx_nrooms < WX_MAXROOMS; off += 50) {
		int idok = 1;			// accept any printable id (a room number, or a node's own code); stop at junk
		for (int i = 0; i < 5; i++) { uint8_t ch = d[off + 1 + i]; if (ch < ' ' || ch > '~') { idok = 0; break; } }
		if (!idok) break;
		// A lost/garbled frame leaves a 0x00 hole in the reassembled stream; YSFGateway space-pads every record field, so a
		// 0x00 anywhere in these 50 bytes means this record was only partly decoded. Stop rather than store a half-record.
		int gap = 0;
		for (int i = 0; i < 50; i++) if (d[off + i] == 0) { gap = 1; break; }
		if (gap) break;
		// Skip a record we already hold: some nodes (e.g. openSPOT) ignore the "start" index and resend the same list for a
		// "more" page instead of paginating, so a dropped duplicate keeps the browsed list from growing with repeats.
		int dup = 0;
		for (int j = 0; j < ysf.wx_nrooms && !dup; j++) { dup = 1; for (int i = 0; i < 5; i++) if ((char)d[off + 1 + i] != ysf.wx_rooms[j].id[i]) { dup = 0; break; } }
		if (dup) continue;
		wx_room_t *r = &ysf.wx_rooms[ysf.wx_nrooms];
		for (int i = 0; i < 5; i++) r->id[i] = (char)d[off + 1 + i];
		r->id[5] = 0;
		wx_text(r->name, d + off + 6, 16);
		uint32_t cnt = 0;
		for (int i = 0; i < 3; i++) { uint8_t ch = d[off + 22 + i]; if (ch >= '0' && ch <= '9') cnt = cnt * 10 + (uint32_t)(ch - '0'); }
		r->count = (uint16_t)cnt;
		ysf.wx_nrooms++;
	}
	ysf.wx_list_seq++;
}
static void wx_dispatch(const uint8_t *d, int len)	// route a reassembled reply by its response code
{
	// Signature "5D <code> 5F" at bytes 1-3. Byte 4 is an implementation-specific id (0x26 software gateway, 0x29 hardware
	// repeater, 0x25 openSPOT connect/disconnect, ...), so we don't gate on its value -- the per-reply checks below validate.
	if (len < 6 || d[1] != 0x5D || d[3] != 0x5F) return;
	// A hardware repeater answers DX/status with the software code + 1 and id byte 0x29 (DX 0x51->0x52, status 0x41->0x42),
	// but its room-list/search reply keeps code 0x46, so route all of 0x51/0x52/0x41/0x42 to wx_reply and 0x46 to the list.
	if (d[2] == 0x51 || d[2] == 0x52 || d[2] == 0x41 || d[2] == 0x42) wx_reply(d, len);	// DX / connect-disconnect status
	else if (d[2] == 0x46) wx_reply_all(d, len);					// ALL room list / search
}
// Data FR reassembly. The node streams one contiguous buffer across blocks BN 0..BT, each carrying frames FN 1..FT (FN 0
// is a CSD header with no data): FN 1 has data in DCH2 only, FN 2.. in both DCHs. For every block after the first, FN 1's
// DCH2 opens with an inserted 0x00 pad and so holds 19 data bytes, not 20 (see YSFGateway createReply). Each frame goes
// at its own fixed offset in the stream, so a frame lost or garbled over the air leaves only a small gap instead of
// aborting the whole reply (a long room list is 30-odd frames; demanding every one is why it never completed before).
// The last frame of the last block, or the terminator (wx_term), dispatches whatever has arrived.
static int wx_off(int bn, int fn)	// byte offset in the reconstructed stream of frame (bn, fn)'s data; fn >= 1
{
	int base = bn == 0 ? 0 : 260 + (bn - 1) * 259;			// block 0 carries 260 bytes, each later block 259
	return base + (fn == 1 ? 0 : (bn == 0 ? 20 : 19) + (fn - 2) * 40);
}
static void wx_frame(const uint8_t *pl)
{
	if (ysf.fn == 0 || ysf.fn > 7 || ysf.bn > 3) return;	// FN 0 is a CSD header (no data); anything out of range is junk
	uint8_t c1[45], c2[45], d1[20], d2[20];
	for (int i = 0; i < 5; i++) { memcpy(c1 + 9 * i, pl + 18 * i, 9); memcpy(c2 + 9 * i, pl + 18 * i + 9, 9); }
	int ok1 = dch(c1, 20, 1, d1), ok2 = dch(c2, 20, 1, d2);
	if (!wx_active && ysf.bn == 0 && ysf.fn == 1) wx_begin();	// fallback start if the header was missed
	if (!wx_active) return;					// data without a start (we joined mid-reply): wait for the next one
	int off = wx_off(ysf.bn, ysf.fn);
	if (ysf.fn == 1) {					// first data frame of a block: DCH2 only (later blocks drop a pad byte)
		int m = ysf.bn ? 19 : 20;
		if (off + m > (int)sizeof wx_buf) return;
		if (ok2) { memcpy(wx_buf + off, d2 + (ysf.bn ? 1 : 0), (size_t)m); if (off + m > wx_max) wx_max = off + m; }
	} else {						// FN 2..FT: 40 data bytes, DCH1 then DCH2, each kept only if it decoded
		if (off + 40 > (int)sizeof wx_buf) return;
		if (ok1) memcpy(wx_buf + off, d1, 20);
		if (ok2) memcpy(wx_buf + off + 20, d2, 20);
		if ((ok1 || ok2) && off + 40 > wx_max) wx_max = off + 40;
	}
	if (ysf.fn == ysf.ft && ysf.bn >= ysf.bt) wx_term();	// last frame of the last block: dispatch what we have
}
static void wx_begin(void) { wx_max = 0; wx_active = 1; memset(wx_buf, 0, sizeof wx_buf); }	// start collecting a fresh reply
static void wx_term(void)	// a WIRES-X reply ended (last frame seen, or a terminator frame arrived): hand it over once
{
	if (!wx_active) return;
	int n = wx_max; wx_active = 0; wx_dispatch(wx_buf, n);
}
void ysf_wx_list_reset(void) { ysf.wx_nrooms = 0; ysf.wx_total = 0; ysf.wx_list_seq++; }
static const fsk4_cfg_t cfg = { 5, sync, 20, 480, frame, 0, 0, 0, 0 };	// 1.5 added a field to fsk4_cfg_t (the extra 0)
// Re-tapping the receiver (including after we transmit a WIRES-X request) resets the decoder, but NOT the browsed room
// list: that is session state the UI accumulates across several requests, cleared only by ysf_wx_list_reset.
void ysf_start(void) { memset(&ysf, 0, (size_t)((char *)&ysf.wx_list_seq - (char *)&ysf)); aq_h = aq_t = iq_h = iq_t = 0; conceal_reset(&ysf_cv); conceal_reset(&ysf_ca); imbe_init(); fsk4_start(&cfg); }
void ysf_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void ysf_poll(void)
{
	for (int k = 0; k < 2 && voice_room(); k++) {
		static int16_t pcm[160];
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
