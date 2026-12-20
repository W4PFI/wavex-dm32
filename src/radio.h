// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: channels and zones, the VFO, scan, dual watch and the band scope. Drives the receiver (rf.c) and fills
// in the home screen's view (rv).
#pragma once
#include <stdint.h>

typedef struct {
	char name[17];
	uint32_t rx, tx;	// Hz
	uint16_t rx_tone, tx_tone;	// 0 none; CTCSS in 0.1 Hz; DCS 0x8000 | octal code (0x4000 set: inverted)
	uint8_t digital;	// a DMR channel in the codeplug
	uint8_t wide;
	uint8_t cc, ts;		// DMR color code, timeslot 1/2
	uint8_t group;		// DMR: 1 group call, 0 private
	uint32_t tg;		// DMR: the talkgroup or ID called
	uint8_t power;		// 1.1.3: 0 the radio's setting, 1 low, 2 mid, 3 high
	uint8_t sq;		// 1.1.3: 0 the radio's setting, 1-10 = SQ 0-9
	uint8_t am;		// 1.1.3: an FM channel received as 1 AM, 2 SSB
	uint8_t rxg;		// 1.1.3: DMR receive talk group list (0 none)
	uint8_t skip;		// 1.3: left out of scans
	// 1.7: each digital mode's own settings, as the record keeps them (chans.h); read and changed through chmode.h.
	// x28 bit 2 (record byte 28 bit 7) says they are set; without it every one is the radio's setting
	uint8_t xt[4];		// record bytes 22-25 on a digital channel (an FM channel's tones are rx_tone / tx_tone)
	uint8_t xb[5];		// record bytes 35-39
	uint8_t x28;		// record byte 28 bits 5-7
} chan_t;

#define MAX_ZONES 12
#define MAX_CH 84

void radio_init(void);			// the codeplug read, the receiver on the last channel
int radio_dmr_cc_mode(int set);	// 1.3: which DMR color codes are received (0 by radio type, 1 the channel's, 2 every one); < 0 reads
int radio_dmr_bset(int set);	// 1.3: the newer RF section's DMR receive set-up (0 finds one, 1..4 that one); < 0 reads
void radio_tick(uint32_t ms);		// the squelch, scan, dual watch, scope sampling
int radio_changed(void);		// something on the home card changed since the last call

// Zones: 0 is WaveX's own list; the rest come from the radio's codeplug
int zone_count(void);
const char *zone_name(int z);
int zone_len(int z);
const chan_t *zone_chan(int z, int i);
int radio_zone(void);
int radio_index(void);
int codeplug_found(void);
const char *radio_boot_note(void);		// 1.3: a message from the start-up for the first screen (0: none), once
int radio_boot_clean(void);		// 1.3, a personal build kept clean (WAVEX_NORPT) only: channels its one-time clean-up took out, -1 if it did not run
int zone_is_mine(int z);			// one of your own channel zones (1.1; editable on the radio)
int zone_mine_index(int z);
int zone_is_codeplug(int z);		// 1.1.3: a zone the old firmware left (read only)
int radio_copy_zone(int z);
int radio_new_zone(const char *name);	// 1.2: chans_new_zone, the zone in use kept
int radio_delete_zone(int z);		// 1.2: one of your zones (a zone number), the zone in use kept		// 1.1.3: a copy as a zone of yours (its number, -1 none)
void radio_channels_reload(void);		// after the website wrote channels		// channels read from the codeplug (0 = none found)
#define ZONE_MEM 1			// zone 1 is your own Memories
#define ZONE_RPT 2			// zone 2 the repeaters; the codeplug's zones follow
void radio_sort_repeaters(int32_t lat_e5, int32_t lon_e5);
int radio_repeater_km10(int i);		// distance of the i-th nearest, 0.1 km

void radio_select(int z, int i);	// channel mode on zone z, channel i
int radio_zone_ch(int z);		// 1.3: the zone is in channel mode (ticked in the ZONES app)
int radio_zone_ch_set(int z, int on);	// 1 done, 0 not written
int radio_zone_ch_count(void);		// ticked zones that have channels and are shown
int radio_zone_ch_other(void);		// on a channel, and another zone in channel mode to go to
int radio_zone_ch_jump(void);		// to that zone's first channel; 0 if there is none
void radio_vfo(uint32_t hz);		// VFO mode on hz
int radio_is_vfo(void);
int radio_sq_now(void);			// 1.1.3: the squelch in use (the channel's own, else the setting)
void radio_set_aprs_hz(uint32_t hz);	// 1.1.3: Settings > APRS frequency
uint32_t radio_aprs_hz(void);
int radio_kiss_here(void);		// EA7JRS: KISS works on the channel tuned (Settings > Cable > KISS on), not the APRS frequency
void radio_set_kiss_here(int on);
int radio_kiss_raw(const uint8_t *f, int n);	// a KISS frame on the channel tuned (its TX frequency); 0 if it couldn't go now
void radio_codeplug_hide(int on);	// 1.1.3: Settings > Old radio zones
void radio_step(int dir);		// Up / Down: next channel, or the VFO by the step
void radio_toggle_vfo(void);		// SK1: VFO <-> channel
uint32_t radio_step_hz(void);
void radio_set_step(uint32_t hz);
void radio_set_wide(int w);		// VFO bandwidth
int radio_wide(void);
int radio_rpt_ok_take(void);		// 1 once after "Repeater answered"
int radio_rpt_fail_take(void);		// 1 once after "Repeater didn't answer"
void radio_tone_find(int on);		// the flat audio to tonefind.c (the Tone app); no voice while it is on
void radio_set_tone(uint16_t tone);	// the VFO's transmit tone or code (CTCSS 0.1 Hz or DCS 0x8000 | code)
void radio_set_rtone(uint16_t tone);	// 1.2.1: and the one it listens for
uint16_t radio_tone(void);		// receive tone of what the radio is on
uint16_t radio_tx_tone(void);
int radio_ham_tx(void);			// transmitting here would be on an amateur band of this IARU region
void radio_set_region(int r);		// 1..3 the IARU region the radio is in (0: not known)
void radio_region_sure(int sure);
int radio_sending_data(void);		// 1.5: a data transmission (a text, a reply, a position): no mic in it	// 1.5: set by hand or from a position (not a time zone's guess): for the encryption check
int radio_region(void);
void radio_set_offset(int32_t hz);
int radio_vfo_extras(void);		// 1.3: 1 the VFO has an offset, 2 a tone or code (to send or to listen for)
void radio_cat_tune(uint32_t rx, uint32_t tx);	// CAT: the VFO on rx, transmitting on tx (kept 20 s after the last change)
void radio_sat_begin(void);		// the Satellites app: the VFO in FM, what the radio was on kept (channel, DMR, SSB...)
void radio_sat_end(void);		// and back (not while transmitting)
int radio_sat_on(void);
void radio_split(uint32_t rx, uint32_t tx, uint16_t tone);	// VFO split (satellites)	// VFO repeater offset (TX = RX + offset)
uint32_t radio_tx_hz(void);
void radio_repeater_mode(int m);	// 0 normal, 1 reverse, 2 talkaround
int radio_repeater_mode_get(void);
int radio_has_split(void);		// receive and transmit differ (a repeater channel)
// Transmit
int radio_ptt(int down);
void radio_mic(uint8_t fm_db, uint8_t dig_db);	// EA7JRS (#76): mic gain for FM, and for the digital modes (0xFF: as FM)		// 1 transmitting; 0 refused (see radio_tx_why)
const char *radio_tx_why(void);
void radio_set_power(int p);		// 0 low (1 W), 1 mid (5 W), 2 high (8-9 W)
void radio_set_tot(uint32_t s);		// transmit timeout, 0 off
void radio_set_roger(int on);
void radio_set_roger_level(int v);	// 1.5: 0 High, 1 Mid, 2 Low
void radio_retune(void);			// 1.5: set the receiver up again as it is
void radio_dmr_replies(int on);		// 1.5 (#75): answer DMR private-call requests, checks, alerts, confirmed texts
void radio_set_busylock(int on);
void radio_burst(int on);		// 1750 Hz tone while transmitting (repeater access)
uint32_t radio_tx_seconds(void);
// Your own channels: zone 1 "Memories"
int radio_save_vfo(void);		// the VFO to the first free memory; its number, or 0 if full
void radio_delete(int z, int i);
void radio_rename(int i, const char *name);	// a memory channel's name	// a memory channel
int radio_free_memory(void);
void radio_monitor(int on);		// hold the squelch open
int radio_monitoring(void);
void radio_hold(int on);
int radio_measure(uint32_t hz);		// one signal reading on hz (dBm), the receiver left there		// broadcast FM or a sweep has the speaker: the receiver stays quiet

// Scan: the current zone's channels, or the VFO's band from the frequency up
void radio_scan(int on);
void radio_scan_mode(int m);		// 0 resume 3 s after the signal, 1 after 5 s anyway, 2 stop on a signal
void radio_scan_skip(int dir);		// while scanning: on at once, this way (Up / Down)
void radio_scan_lockout(void);		// while scanning: this one out until power-off
int radio_scan_lockouts(void);
void radio_scan_unlock_all(void);
int radio_scanning(void);
// Dual watch: also listens to side B
void radio_force_fm(int on);		// EA7JRS: FM on the frequency while an app decodes its audio (no digital mode, dual watch, scan)
void radio_dual(int on);
int radio_dual_on(void);
void radio_set_b_side(int vfo, int z, int i, uint32_t hz, int mode);	// the other side: a channel, or the VFO on hz in mode (Settings > Mode)
int radio_on_b(void);			// dual watch has side B on the receiver now
void radio_b_back(void);		// a key pressed: side A on the receiver again
void radio_chan_tg(uint32_t tg);	// a talk group called on the DMR channel in use (0: the channel's own)
void radio_chan_call(uint32_t id, int group);	// 1.6: an ID or talk group called on the DMR channel or DMR VFO in use (group 0: private)
int radio_dmr_in_use(void);		// 1.6: on a DMR channel or the VFO in DMR
int radio_chan_dmr(void);		// on a DMR channel (not the VFO)

// Band scope: n samples of the signal around the frequency, step apart
#define SCOPE_N 41
void scope_start(uint32_t center, uint32_t step);
void scope_stop(void);
int scope_pass(void);			// full sweeps done
extern int16_t scope_dbm[SCOPE_N];
uint32_t scope_center(void);
uint32_t scope_step(void);

// Recent: signals heard, newest first
#define NRECENT 24
typedef struct { char name[13]; uint32_t hz, src; uint8_t hour, minute; uint16_t secs; int16_t dbm; } recent_t;	// src: a DMR caller's ID
extern recent_t recent[NRECENT];
extern int recent_n;

// Decoders and APRS
#define DEC_APRS 1
#define DEC_PAGER 2
#define DEC_SIG 4		// DTMF, MDC-1200, Morse (analog.c)
#define DEC_TEXT 8		// WaveX texts in the background (Text alerts): from the normal FM audio
#define DEC_SSTV 16		// the SSTV app (sstv.c)
#define DEC_AUDIO 32		// the FM audio to the computer (net.c, Network on the cable)
#define DEC_SAME 64		// SAME headers (same.c): on the NOAA channels by themselves
void radio_decoders(int mask);		// which decoders listen (their apps are open)
const char *radio_beacon(void);		// send an APRS position now; what happened
const char *radio_beacon_last(uint32_t *try_s, uint32_t *ok_s, int *by_dmr);	// 1.5: the last try's words (0: none) and seconds since it and since the last one sent

// DMR on the VFO, and your ID
void radio_set_dmr(int on, int cc, int ts, uint32_t tg);
void radio_quick_tscc(int ts, int cc);	// Quick settings (PR #153): the DMR channel's slot and colour code for now (not saved)
void radio_quick_clear(void);		// back to what the channel says (talk group, slot, colour code)
int radio_quick_active(void);
uint32_t radio_quick_tg(void);		// the talk group the channel (or the VFO) talks to now
uint32_t radio_dmr_id(void);
int radio_gate_why(void);		// 1.7 test2: why the call heard is muted: 1 another code (DG-ID, NAC, RAN, colour code, CAN), 2 not for this channel
void radio_dpmr_ids(uint32_t *me, uint32_t *to);	// 1.7: dPMR's IDs PTT sends with now (chmode.h's numbers; me 0: none set)

extern uint8_t dsp_load;		// % of the time in the NXDN / P25 demodulator and vocoder
void radio_set_p25(uint16_t nac, uint16_t tg);	// what P25 transmit sends
uint16_t radio_p25_nac(void);
uint16_t radio_p25_tg(void);
int radio_p25_tx(void);			// 1 talking, 2 finishing
void radio_roam_set(int mode, int below_dbm, uint32_t after_ms);	// EA7JRS (#66): 0 off, 1 on, 2 keeping your talk group
int radio_roam_now(void);		// look for a better repeater now; 0 if not on a DMR repeater channel
int radio_roam_mode(void);
int radio_roam_kept(void);		// on a repeater reached by roaming, with the talk group you brought
void radio_dst_set(uint32_t id, int group);	// DMR: talk to this talk group (group 1) or ID (0) on the channel in use
void radio_dst_clear(void);		// back to the channel's own talk group
int radio_dst_active(void);		// a destination from Contacts is in use on this channel
int radio_dst_group(void);		// the call type PTT uses now: 1 group, 0 private
uint32_t radio_chan_own_tg(void);	// the channel's own talk group
int radio_trunk(int on);			// P25 trunking on the current frequency (the control channel)
int radio_trunking(void);
int radio_trunk_cc_lost(void);		// P25: no control channel for 3 s (trying the others)
int radio_trunk_lockout(void);		// P25: skip the talk group playing now (returns how many are skipped, 0: none playing)
int radio_trunk_lockouts(void);
int radio_trunk_voice(uint32_t *hz, uint16_t *tg);	// 1 on a voice channel now
uint32_t radio_trunk_cc(void);
void radio_trunk_filter(uint16_t tg);		// follow only this talk group (0 all)
uint16_t radio_trunk_filter_tg(void);
void radio_set_analog(int dec, int mdc, uint16_t unit, int vox, int talk_permit);
int radio_vox_on(void);			// 1.5: VOX is on and listening (FM)
int radio_dtmf(char key);
void radio_tick_dtmf_off(void);		// while transmitting FM: send a DTMF digit
void radio_trunk_systems(const uint32_t *hz, int n);	// control channels to scan (up to 4)
int radio_trunk_system(void);		// which of them now (1..), 0 one system
void radio_trunk_priority(uint16_t tg);	// this talk group pre-empts
void radio_text_listen(int on);		// the Text app open: listen for WaveX texts here
int radio_text_send(const char *t);
int radio_text_send_to(const char *t, uint32_t dst, int group);	// Chats: a DMR text to an ID (group 0) or talk group, on the DMR channel in use
int radio_mem_add(const char *name, uint32_t rx, uint32_t tx, uint16_t rxt, uint16_t txt, int wide);
int radio_share_position(void);
void radio_set_c4fm_gps(int on);	// EA7JRS: Share GPS: our position in C4FM transmissions too, as a Yaesu sends it, and (PR #113) in M17's LSF META, as OpenRTX does
int radio_ysf_wx(int cmd, uint32_t room, const char *name);	// EA7JRS (PR #120): also 4 the node's rooms, 5 a search by name (room: the first)
int radio_ysf_wx_id(const char *id);	// connect to a browsed room by its exact ID (numeric or a node code like "***P0")
int radio_ysf_dtmf(const char *keys);	// EA7JRS (PR #120): DTMF keys to YSFGateway (A290: FCS00290; #: off)
int radio_digital(void);			// the channel's digital mode: 0 FM, 1 DMR, 2 NXDN, 3 P25, 4 NXDN 9600, 5 dPMR, 6 YSF, 7 M17, 8 D-STAR
int radio_rpt_state(void);		// 1.7: DMR through a repeater, transmitting: 1 waking it, 2 it answered; 0 direct / not
int radio_ysf_vw(void);			// 1.7: YSF sends VW (1, full rate) or DN (0) now: the channel's own, else the radio's
int radio_ysf_vw_default(void);
void radio_set_ysf_vw_default(int on);
int radio_dgid_sent(int *from);	// the YSF DG-ID sent now; from 0 as heard, 1 Reflectors, 2 the channel's, 3 typed on this channel
void radio_dgid_typed(int d);		// a DG-ID typed in Reflectors (-1: as heard); it beats the channel's until another channel
int radio_dgid_cmd(void);		// the DG-ID of a WIRES-X command (00 on a channel with its own: YSFGateway)
int radio_dstar_via(char rpt1[9], char rpt2[9]);	// D-STAR through a gateway: its RPT1 / RPT2 (0: direct)
int radio_ds_route(char rpt1[9], char rpt2[9]);	// 1.7: the same for the route in use (the channel's own, else the radio's)
const chan_t *radio_dch(void);			// 1.7: the channel in use (0 on the VFO)
uint32_t radio_ch_tg(void);			// 1.7: its talk group now (a call's for the time being), 0 on the VFO
int radio_p25_nac_now(void); int radio_nxdn_ran_now(void); int radio_m17_can_now(void); int radio_dpmr_cc_now(void);	// 1.7: what is sent now
uint32_t radio_p25_tg_now(void); uint32_t radio_p25_id_now(void); int radio_p25_nac_own(void);
int radio_gw_send(const char *s, uint32_t n);
void radio_ssdv(int baud);		// the SSDV app: FSK images from the flat audio at 4800 / 2400 Bd, 0 off (EA7JRS)	// a gateway command: PTT with s (D-STAR UR, M17 destination) or n (TG / ID)
int radio_repeaters_web(void);		// repeaters loaded from the website (count), 0: WaveX's own list
void radio_repeaters_reload(void);	// WIRES-X on a YSF channel: 1 search, 2 connect, 3 disconnect		// DMR: our position to the TG / ID just called (1 if it went)
void radio_call_target(uint32_t dst);
void radio_call_channel(uint32_t hz, int cc, int ts, uint32_t tg);	// the radio to the call channel (DMR), what it was on kept
void radio_call_restore(void);		// and back	// the Call app: PTT makes a private call to dst (0: back to normal)
int radio_call_ready(void);		// DMR on and an ID set
int radio_call_secure(void);		// the call's voice goes encrypted (a privacy key on, not a ham band)
int radio_call_signal(uint32_t dst, char kind);	// R ring, A answer, D decline, E end	// DMR text in DMR, else a WaveX text
// 1.3: a channel left out of every scan for good. Your own channels keep it in their record, the Memories in
// their slot, the WaveX zone in the saved block (its NOAA channels start out skipped: they never stop talking)
int radio_chan_skip(int z, int i);
int radio_chan_skip_set(int z, int i, int on);	// 1 kept; 0: this zone's channels can't keep it
int radio_scan_skip_last(void);			// the channel * just locked out: for good (1 kept)
void radio_scan_zone0(int shown);		// the WaveX zone is in the zone list (Settings)
int radio_aprs_raw(const uint8_t *f, int n);	// an AX.25 frame out on the APRS frequency (KISS, the APRS app); 0 busy
int radio_aprs_rx_busy(void);		// 1.5: a packet coming in on the APRS frequency (the channel is busy, heard or not)
int radio_duty_ok(void);		// 1.5 (PR #86): under 50 % on the air in the last 6 minutes (else why says so)
uint32_t radio_duty_ms(void);		// ms on the air in the last 6 minutes
void radio_duty_add(uint32_t ms);
void radio_hotspot(int on, uint32_t hz, int cc);	// hotspot mode: DMR receive on hz (0: back to the channel)
int radio_power(void);
// 1.1
void radio_set_scan_all(int on);		// the scan goes through every one of your zones (and the codeplug's)
void radio_set_prio_watch(int on);		// a look at the priority channel every 2 s (scanning or not)
void radio_set_prio(int z, int i);
int radio_prio(int *z, int *i);			// 1 if one is set
void radio_set_saver(int on);			// battery saver: the receiver naps after 10 quiet seconds
void radio_set_wxalert(int on);			// listen for the NOAA 1050 Hz alert tone every 5 s
int radio_wx_alert(void);			// 1 while an alert plays
uint32_t radio_wx_alert_hz(void);
void radio_wx_alert_dismiss(void);
void radio_wx_alert_start(uint32_t hz);	// a SAME header for you: the alert, on that NOAA channel
void radio_wx_quiet(uint32_t ms);	// a SAME header not for you: the 1050 Hz tone that follows it doesn't sound
int radio_peek(uint32_t hz);		// a quick reading of another frequency and back (-200: not now, something is heard)
void radio_wake(void);				// a key was pressed: no nap now
