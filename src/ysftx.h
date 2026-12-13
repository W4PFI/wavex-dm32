// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: YSF DN transmit on the physical layer
#pragma once
#include <stdint.h>
typedef struct { char call[11]; uint8_t dgid; } ysftx_cfg_t;
typedef struct { uint32_t frames, voice, silence; } ysftx_stats_t;
extern ysftx_stats_t ysftx_stats;
void ysftx_start(const ysftx_cfg_t *c);
void ysftx_pcm(const int16_t *x, int n);
void ysftx_poll(void);
void ysftx_stop(void);
int ysftx_chunk(uint8_t out[36]);
void ysftx_wx(const ysftx_cfg_t *c, const uint8_t unit[20]);		// a WIRES-X request (then ysftx_chunk to its end)
void ysftx_wx_long(const ysftx_cfg_t *c, const uint8_t *cmd, int len);	// a request longer than one frame (the room search)
int ysftx_wx_unit(int cmd, uint32_t room, uint8_t serial, uint8_t out[20]);	// 1 DX/status, 2 connect to room, 3 disconnect, 4 list rooms (room = 1-based start)
int ysftx_wx_connect_id(const char *id, uint8_t serial, uint8_t out[20]);	// connect to a browsed entry by its exact 5-char ID
int ysftx_wx_search(const char *text, uint32_t start, uint8_t serial, uint8_t out[28]);	// search rooms by name (1-based start)
