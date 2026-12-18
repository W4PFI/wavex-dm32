// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Yaesu System Fusion receive (DN and VW voice, callsigns, DG-ID)
#pragma once
#include <stdint.h>
typedef struct {
	uint32_t frames, voice, bad, ids;
	uint8_t active, fi, fn, ft, dt, dgid, bn, bt;	// (EA7JRS: bn, bt: the block and blocks less one, of a long data reply)
	char src[11], dst[11];
	// WIRES-X: the last answer from the node (YSFGateway / a WIRES-X node), from a Data FR transmission
	uint32_t wx_seq, wx_node_id, wx_room; uint8_t wx_cmd, wx_status;	// status 0 offline, 1 busy, 2 not linked, 3 linked
	char wx_node[11], wx_name[17];
	// EA7JRS: the GPS position a Yaesu radio sent in this transmission (ysf_gps.c): gps_seq counts them
	uint32_t gps_seq;
	int32_t gps_lat, gps_lon; const char *gps_radio;
} ysf_state_t;
extern ysf_state_t ysf;
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): a node's list of rooms (WIRES-X "all" or a search by name, as YSFGateway
// sends them: up to 20 a reply, with the total), read while it arrives into the buffer the WIRES-X tool gives (0: not read)
typedef struct { char id[6]; uint8_t users; char name[17], desc[15]; } ysf_wx_room_t;	// id kept as text: openSPOT/cross-mode rooms use non-numeric ids (e.g. "***P0")
typedef struct {
	uint32_t seq;			// counts every change (a room read, the end)
	uint16_t total; uint8_t n, done;	// done: 0 arriving, 1 complete, 2 cut short or a bad checksum
	ysf_wx_room_t r[50];			// a node (WPSD) may answer one request with several lists (YSF rooms, then the XLX modules); keep them all, deduped
	uint8_t raw[50];		// the room being read
} ysf_wx_list_t;
extern ysf_wx_list_t *ysf_wx_list;
void ysf_start(void);
void ysf_samples(const int16_t *x, int n);
void ysf_poll(void);
