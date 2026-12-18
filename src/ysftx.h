// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: YSF DN and (1.7) VW transmit on the physical layer
#pragma once
#include <stdint.h>
typedef struct { char call[11]; uint8_t dgid; uint8_t gps; int32_t lat, lon; uint8_t vw; } ysftx_cfg_t;	// 1.7: vw 1: VW (full-rate voice), 0: DN	// (EA7JRS: gps 1: our position in the DCH of frames 6 and 7, as Yaesu radios send theirs)
typedef struct { uint32_t frames, voice, silence; } ysftx_stats_t;
extern ysftx_stats_t ysftx_stats;
void ysftx_start(const ysftx_cfg_t *c);
void ysftx_pcm(const int16_t *x, int n);
void ysftx_poll(void);
void ysftx_stop(void);
int ysftx_chunk(uint8_t out[36]);
void ysftx_wx(const ysftx_cfg_t *c, const uint8_t *unit, int len);	// a WIRES-X request of 20 or 60 bytes (then ysftx_chunk to its end)
int ysftx_wx_unit(int cmd, uint32_t room, uint8_t serial, uint8_t out[20]);	// 1 search, 2 connect to room, 3 disconnect
int ysftx_wx_connect_id(const char *id, uint8_t serial, uint8_t out[20]);	// connect to a browsed entry by its exact 5-char ID
// EA7JRS: also 4 the node's rooms from number arg, 5 rooms with name in theirs from number arg; the length to send (0 bad)
int ysftx_wx_req(int cmd, uint32_t arg, const char *name, uint8_t serial, uint8_t out[60]);
void ysftx_dtmf(const ysftx_cfg_t *c, const char *keys);	// EA7JRS: DTMF keys for YSFGateway, as a DN transmission (then as a talk)
int ysftx_dtmf_done(void);		// EA7JRS: the keys are out: the transmission is ending
