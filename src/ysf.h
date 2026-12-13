// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Yaesu System Fusion receive (DN and VW voice, callsigns, DG-ID)
#pragma once
#include <stdint.h>
#define WX_MAXROOMS 100			// most rooms we keep from a node's list (browsed 20 at a time)
typedef struct { char id[6]; char name[17]; uint16_t count; } wx_room_t;	// one row of a WIRES-X room list
typedef struct {
	uint32_t frames, voice, bad, ids;
	uint8_t active, fi, fn, ft, dt, dgid, bn, bt;	// bn/bt: block number/total, for multi-block WIRES-X data
	char src[11], dst[11];
	// WIRES-X: the last answer from the node (YSFGateway / a WIRES-X node), from a Data FR transmission
	uint32_t wx_seq, wx_node_id, wx_room; uint8_t wx_cmd, wx_status;	// status 0 offline, 1 busy, 2 not linked, 3 linked
	char wx_node[11], wx_name[17];
	// WIRES-X room list (the ALL reply), browsed 20 at a time and appended
	uint32_t wx_list_seq;		// bumps whenever the stored list changes
	// NOTE: ysf_start() zeroes the struct only up to wx_list_seq, so this and the fields below survive a decoder restart.
	uint32_t wx_stat_seq;		// bumps on every DX/status reply; unlike wx_seq it is NOT reset by a TX/retune, so a pending connect can tell a fresh reply apart from the pre-TX one
	uint16_t wx_total;		// how many rooms the node reports in all
	uint8_t wx_nrooms;		// how many we have stored so far
	wx_room_t wx_rooms[WX_MAXROOMS];
} ysf_state_t;
extern ysf_state_t ysf;
void ysf_start(void);
void ysf_samples(const int16_t *x, int n);
void ysf_poll(void);
void ysf_wx_list_reset(void);		// clear the stored room list before a fresh browse
