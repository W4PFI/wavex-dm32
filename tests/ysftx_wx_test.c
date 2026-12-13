// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: host test for the WIRES-X request encoder (ysftx_wx_unit). Expected byte sequences for all four commands,
// framed as YSFGateway reads them: serial, 5D <code> 5F, a device-id byte at 4, the argument from byte 5, ETX, checksum.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/ysftx.h"

// ysftx.c pulls these in but the encoder does not use them; stub for the link.
void codec_encode(const int16_t *pcm, uint8_t *bits) { (void)pcm; (void)bits; }
int fec_golay24(uint32_t cw, uint32_t *d) { (void)cw; (void)d; return 0; }

static int fails, checks;
#define CK(cond) do { checks++; if (!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)

// The whole frame: a self-consistent sum through the ETX, ETX just before it.
static void check_frame(const uint8_t *o, int end)
{
	CK(o[end] == 0x03);				// ETX
	uint8_t s = 0; for (int i = 0; i <= end; i++) s += o[i];
	CK(o[end + 1] == s);				// 8-bit checksum through the ETX
}

int main(void)
{
	uint8_t o[20];

	// DX / status (cmd 1): serial 7, no argument -> ETX directly after 5F at byte 4 (no device-id byte)
	CK(ysftx_wx_unit(1, 0, 7, o) == 1);
	CK(o[0] == 7 && o[1] == 0x5D && o[2] == 0x71 && o[3] == 0x5F);
	check_frame(o, 4);

	// Disconnect (cmd 3): like DX but code 2A
	CK(ysftx_wx_unit(3, 0, 8, o) == 1);
	CK(o[0] == 8 && o[1] == 0x5D && o[2] == 0x2A && o[3] == 0x5F);
	check_frame(o, 4);

	// Connect (cmd 2) to room 31310: code 23, the 5 digits at bytes 5-9 (byte 4 is a blank placeholder), ETX at 10
	CK(ysftx_wx_unit(2, 31310, 9, o) == 1);
	CK(o[1] == 0x5D && o[2] == 0x23 && o[3] == 0x5F && o[4] == ' ');
	CK(!memcmp(o + 5, "31310", 5));
	check_frame(o, 10);

	// Connect pads a short room id with leading zeros (room 5 -> "00005")
	CK(ysftx_wx_unit(2, 5, 1, o) == 1);
	CK(!memcmp(o + 5, "00005", 5));
	check_frame(o, 10);

	// ALL / room list (cmd 4), page start 1: code 66, "01" then a 3-digit 1-based start, at bytes 5-9
	CK(ysftx_wx_unit(4, 1, 10, o) == 1);
	CK(o[1] == 0x5D && o[2] == 0x66 && o[3] == 0x5F && o[4] == ' ');
	CK(!memcmp(o + 5, "01001", 5));
	check_frame(o, 10);

	// ALL page start 21 -> "01021"
	CK(ysftx_wx_unit(4, 21, 11, o) == 1);
	CK(!memcmp(o + 5, "01021", 5));
	check_frame(o, 10);

	// Connect-by-ID echoes a node's exact 5-char record ID. Numeric (a reflector) matches the cmd-2 encoder's framing.
	CK(ysftx_wx_connect_id("31310", 9, o) == 1);
	CK(o[1] == 0x5D && o[2] == 0x23 && o[3] == 0x5F && o[4] == ' ');
	CK(!memcmp(o + 5, "31310", 5));
	check_frame(o, 10);

	// Connect-by-ID with a non-numeric node code (an openSPOT profile) is sent verbatim, not reinterpreted as a number
	CK(ysftx_wx_connect_id("***P0", 12, o) == 1);
	CK(!memcmp(o + 5, "***P0", 5));
	check_frame(o, 10);

	// A short stored ID is space-padded to 5 bytes
	CK(ysftx_wx_connect_id("12", 3, o) == 1);
	CK(!memcmp(o + 5, "12   ", 5));
	check_frame(o, 10);

	// Search by name (cmd is an ALL_REQ with "11"): 3-digit start, then a 16-char uppercased, space-padded string, ETX at 26
	uint8_t s28[28];
	CK(ysftx_wx_search("tgif", 1, 4, s28) == 1);
	CK(s28[0] == 4 && s28[1] == 0x5D && s28[2] == 0x66 && s28[3] == 0x5F);
	CK(s28[5] == '1' && s28[6] == '1');
	CK(!memcmp(s28 + 7, "001", 3));
	CK(!memcmp(s28 + 10, "TGIF            ", 16));	// lowercased input is uppercased and padded to 16
	check_frame(s28, 26);

	// Search paging uses a 1-based start (21 -> "021"); a full 16-char string is not truncated or padded
	CK(ysftx_wx_search("ABCDEFGHIJKLMNOP", 21, 5, s28) == 1);
	CK(!memcmp(s28 + 7, "021", 3));
	CK(!memcmp(s28 + 10, "ABCDEFGHIJKLMNOP", 16));
	check_frame(s28, 26);

	// Rejected arguments
	CK(ysftx_wx_unit(0, 0, 1, o) == 0);		// bad command
	CK(ysftx_wx_unit(5, 0, 1, o) == 0);
	CK(ysftx_wx_unit(2, 100000, 1, o) == 0);	// connect room too big (> 5 digits)
	CK(ysftx_wx_unit(4, 1000, 1, o) == 0);		// ALL start too big (> 3 digits)

	printf("%s: ysftx_wx_unit (%d checks)\n", fails ? "FAIL" : "PASS", checks);
	return fails ? 1 : 0;
}
