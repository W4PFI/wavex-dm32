// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 screens. Coordinates are inside the visible area (220 x 310): the case's bezel hides the panel's edges.
// The APRS app (aprs_ui.inc): Copyright (C) 2026 Manuel - EA7JRS
#include "mini.h"
#include "ui.h"
#include "track.h"
#include "fmpre.h"
#include "chans.h"
#include "gfx.h"
#include "gps.h"
#include "geo.h"
#include "tonefind.h"
#include "same.h"
#include "region.h"
#include "fmath.h"
#include "fonts.h"
#include "icons.h"
#include "radio.h"
#include "rf.h"
#include "flash.h"
#include "settings.h"
#include "p25.h"
#include "board.h"
#include "p25tx.h"
#include "nxdn.h"
#include "ysf.h"
#include "analog.h"
#include "wxtext.h"
#include "c7000.h"
#include "voice.h"
#include "aprs.h"
#include "pocsag.h"
#include "sstv.h"
#include "sstvtx.h"
#include "flex.h"
#include "sats.h"
#include "codec.h"
#include "dmr.h"
#include "iddb.h"
#include "gps.h"
#include "fsk4.h"
#include "crypt.h"
#include "port.h"
#include "net.h"
#include "hotspot.h"
#include "t3.h"
#include "m17.h"
#include "dpmr.h"
#include "dstar.h"
#include "cal.h"

#include "version.h"
#define VERSION WAVEX_VERSION

radio_view_t rv;

enum { S_HOME, S_APPS, S_SETTINGS, S_ABOUT, S_APP, S_PIN, S_PC };	// S_PC (1.3.1): the PC at work over the cable
enum { A_P25, A_SCOPE, A_SCAN, A_CONTACTS, A_ZONES, A_CHANNELS, A_RECENT, A_APRS, A_SAT, A_WEATHER, A_REPEAT,
       A_FM, A_PAGER, A_DUAL, A_CLOCK, A_TOOLS, A_TEXT, A_GPS, A_KEYTEST, A_RADIOCHK, A_SIGNALS, A_HUNT, A_GAME, A_RSSI, A_TONE, A_MORSE, A_CALL, A_REF, A_LIGHT, A_CB, A_CLONE, A_SMETER, A_WAYPT, A_DTMF, A_WIRESX, A_NET,
       A_CHEDIT, A_FIND, A_VOR, A_FCOUNT, A_TRACKAPP, A_WXALERT, A_NUMENT, A_SSTV, A_DMRCHK, A_GW, A_SSDV, A_NONE };	// A_GW: Reflectors (gw.inc, EA7JRS); A_SSDV: SSDV images (ssdv.inc, EA7JRS)
static int set_grp = -1, set_grp_i;
static int set_par = -1, set_par_i, set_par_top;	// 1.2.1: a page opened from a row of a group (CTCSS, DCS): where to go back to
static int screen, app_i, set_i, set_top, app_id = A_NONE, tool_i, page_last = -1;
static uint32_t toast_ms, sw_ms, sw_run, idle_key_ms;
static int theme_redraw;
// APRS+ themes (Copyright (C) 2026 Manuel - EA7JRS): auto, light,
// dark and night (tactical) in amber, red, green or night blue. Auto is the light one while the sun is up where we are
// (over -0.833 degrees, with the GPS position or the last one and the GPS time) and the dark one after sunset; with no
// position or time, light from 8 to 20 h local
static int sun_up(void)
{
	int32_t la = gps.fix || gps.had_fix ? gps.lat_e5 : saved.last_lat, lo = gps.fix || gps.had_fix ? gps.lon_e5 : saved.last_lon;
	if (la == 0x7FFFFFFF || gps.year == 0 || gps.month == 0) return rv.hour >= 8 && rv.hour < 20;
	double jd = jd_of(2000 + gps.year, gps.month, gps.day, gps.hour, gps.minute, gps.second);
	return geo_sun_alt(jd, la / 1e5, lo / 1e5) > -0.833;
}
static int aprs_theme(int v) { return v == 10 ? (sun_up() ? 9 : 10) : v - 2; }	// gfx_theme 9 light, 10 dark, 11-14 night
static int pin_new, pin_n; static char pin_try[5], pin_first[5];
static void pin_draw(void);
static void ui_key2(int k);
static void detect_start(void);
static uint32_t tm_ms, tm_set, tm_run, tm_mode, tm_alarm;	// the countdown timer (Clock, #)
static int entry_big;		// * while typing (Wide receive): four MHz digits, 1000.000 and up
static char entry[8];		// frequency typed on home: up to 7 digits (MHz then kHz), "" when not typing
static char chn_entry[6];	// 1.1.3: a channel number typed on home in channel mode (GitHub #16), "" when not typing
static int fm_on;		// broadcast FM playing
static uint32_t fm_khz = 100000;
static char fm_dig[5]; static int fm_n;
static int fm_list, fm_sel;	// the preset list is showing; the one picked (src/fmpre.h)	// a frequency being typed: 999 = 99.9, 1011 = 101.1

// ---- small text helpers (no printf on the radio) ----
static char *put_u(char *p, uint32_t v, int digits, char pad)
{
	char t[12];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
	while (n < digits) t[n++] = pad;
	while (n) *p++ = t[--n];
	*p = 0;
	return p;
}
static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_freq(char *p, uint32_t hz, int decimals)	// 146520000 -> "146.5200"
{
	p = put_u(p, hz / 1000000, 1, ' ');
	*p++ = '.';
	uint32_t frac = hz % 1000000;
	for (int i = 6; i > decimals; i--) frac /= 10;
	return put_u(p, frac, decimals, '0');
}
static char *put_fix(char *p, int32_t v, int decimals)	// 4071280, 5 -> "40.71280"
{
	if (v < 0) { *p++ = '-'; v = -v; }
	uint32_t d = 1;
	for (int i = 0; i < decimals; i++) d *= 10;
	p = put_u(p, (uint32_t)v / d, 1, ' ');
	if (decimals) { *p++ = '.'; p = put_u(p, (uint32_t)v % d, decimals, '0'); }
	return p;
}
static const char *mode_name(int m) { static const char *n[] = { "FM", "DMR", "P25", "NXDN", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB", "AM" }; return n[m >= 0 && m < 11 ? m : 0]; }
static color_t mode_color(int m) { static const color_t c[] = { C_GREEN, C_BLUE, C_PURPLE, C_ORANGE, C_ORANGE, C_TEAL, C_PINK, C_RED, C_CYAN, C_YELLOW }; return c[m >= 0 && m < 10 ? m : 0]; }

static uint8_t lt_day, lt_month, lt_year, lt_dst, time_known;
static char last_name[17];
static uint32_t last_hz;
static uint8_t last_scan, last_dual, last_tx, last_mode;
static uint32_t last_src, last_tg;	// local date from the GPS (see local_time)

// ---- settings (declared early: other screens read them) ----
typedef struct { const char *name; uint8_t icon; color_t color; uint8_t n; const char *const *values; uint8_t v; } setting_t;
static const char *const v_sq[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
static const char *const v_step[] = { "2.5k", "5k", "6.25k", "12.5k", "25k" };
static const uint32_t step_hz[] = { 2500, 5000, 6250, 12500, 25000 };
static const char *const v_bw[] = { "Narrow", "Wide" };
static const uint16_t ctcss[] = { 0, 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109,
	1148, 1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773, 1799, 1835,
	1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 2541 };
static const char *const v_ctcss[] = { "Off", "67.0", "69.3", "71.9", "74.4", "77.0", "79.7", "82.5", "85.4", "88.5",
	"91.5", "94.8", "97.4", "100.0", "103.5", "107.2", "110.9", "114.8", "118.8", "123.0", "127.3", "131.8", "136.5",
	"141.3", "146.2", "150.0", "156.7", "159.8", "162.2", "165.5", "167.9", "171.3", "173.8", "177.3", "179.9",
	"183.5", "186.2", "189.9", "192.8", "196.6", "199.5", "203.5", "206.5", "210.7", "218.1", "225.7", "229.1",
	"233.6", "241.8", "250.3", "254.1" };
static const char *const v_pow[] = { "Low", "Mid", "High" };
static const char *const v_light[] = { "10 s", "30 s", "1 min", "5 min", "Always" };
static const char *const v_onoff[] = { "Off", "On" };
static const char *const v_roger[] = { "Off", "On", "Long", "Low", "Melody" };	// 1.5 (Discord): longer, lower and three-note roger beeps
static const char *const v_onrev[] = { "On", "Off" };
static const char *const v_theme[] = { "WaveX", "Night red", "Black/orange", "Light", "Deep sea", "Graphite", "Contrast", "Pink", "Auto", "Green", "APRS+ auto", "APRS+ light", "APRS+ dark", "APRS+ amber", "APRS+ red", "APRS+ green", "APRS+ blue", "Outdoor" };	// 1.2: Green (Discord); APRS+: auto by the sun, light, dark, night in four colours
static const char *const v_region[] = { "Auto", "IARU R1", "IARU R2", "IARU R3" };	// the band plan for what sends by itself (region.c)
static const char *const v_apath[] = { "WIDE1,2", "WIDE2-1", "WIDE2-2", "WIDE1-1", "None" };	// 1.2: the APRS path (GitHub #15)
static const char *const v_pgalert[] = { "Light + sound", "Light", "Off" };	// 1.2: a new page (0 = the default, also for radios that saved before)
static const char *const v_pgmode[] = { "POCSAG + FLEX", "POCSAG only", "FLEX only" };	// 1.3: which pager decoders run (0 = both, also for radios that saved before)
static const char *const v_led[] = { "Off", "RX / TX", "RX/TX + blink", "All" };	// (All: led.h, Copyright (C) 2026 Manuel - EA7JRS)	// 1.2: the top LED (GitHub #24)
static const char *const v_alock[] = { "Off", "1 min", "2 min", "5 min", "10 min" };
static const char *const v_pin[] = { "Off", "On" };
static const char *const v_dlevel[] = { "Off", "Auto" };
static const char *const v_scanres[] = { "Carrier", "5 s", "Stop" };
static const char *const v_btrim[] = { "0", "+0.1 V", "+0.2 V", "+0.3 V", "-0.3 V", "-0.2 V", "-0.1 V" };
static const char *const v_sk2[] = { "FM radio", "Flashlight", "Monitor", "Scan", "Call app", "S-meter", "Roam now" };
static const char *const v_trim[] = { "0", "+1 ppm", "+2 ppm", "+3 ppm", "+4 ppm", "+5 ppm", "-5 ppm", "-4 ppm", "-3 ppm", "-2 ppm", "-1 ppm" };
static const char *const v_bright[] = { "100%", "75%", "50%", "25%" };
static const char *const v_dimmode[] = { "Dim", "Dim + signal", "Dark" };
static const char *const v_callch[] = { "441.000", "446.075", "446.500", "433.450" };
static uint32_t skip_ms = 999999;	// 1.3: since * locked a channel out of the scan (* again within 3 s: for good)
static const char *const v_scanall[] = { "This zone", "My zones", "All zones" };	// 1.3: three (1 was "All zones": your zones)
static const char *const v_sleep[] = { "Off", "15 min", "30 min", "1 hour", "2 hours" };
static const char *const v_track[] = { "Off", "Every 10 s", "Every 30 s", "Every 1 min", "Every 5 min" };
static const char *const v_satalarm[] = { "Off", "5 min before", "10 min before" };
static const char *const v_keyact[] = { "Default", "FM radio", "Flashlight", "Monitor", "Scan", "Call app", "S-meter", "VFO / channel", "Next zone",
	"TX power", "Key lock", "Dual watch", "Text app", "GPS", "Weather", "Find channel" };
static const uint32_t callch_hz[] = { 441000000, 446075000, 446500000, 433450000 };
static const char *const v_apo[] = { "Off", "30 min", "1 h", "2 h", "4 h" };
// Time zones by name, with daylight saving worked out from the date (US and European rules)
// 1.1.3: zones for the rest of the world (GitHub/Discord: no New Zealand), the first 11 as before (saved by number);
// offsets in minutes (India +5:30, Adelaide +9:30, Newfoundland -3:30); daylight saving 3 Australia, 4 New Zealand
static const char *const v_tz[] = { "Hawaii", "Alaska", "Pacific", "Mountain", "Arizona", "Central", "Eastern", "Atlantic", "UTC", "London", "Paris",
	"Athens", "Moscow", "Dubai", "India", "Bangkok", "China", "Perth", "Tokyo", "Adelaide", "Sydney", "Brisbane", "Auckland",
	"Newfoundland", "Brazil", "Azores", "Johannesburg", "UTC offset" };	// 1.3: the last one: any offset, typed (GitHub #29)
#define NTZ ((int)(sizeof v_tz / sizeof v_tz[0]))
#define TZ_CUSTOM (NTZ - 1)
static const int16_t tz_min[] = { -600, -540, -480, -420, -420, -360, -300, -240, 0, 0, 60,
	120, 180, 240, 330, 420, 480, 480, 540, 570, 600, 600, 720, -210, -180, -60, 120, 0 };
static const uint8_t tz_dst[] = { 0, 1, 1, 1, 0, 1, 1, 1, 0, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0, 3, 3, 0, 4, 1, 0, 2, 0, 0 };	// 0 none, 1 US, 2 EU, 3 AU, 4 NZ
_Static_assert(sizeof tz_min / sizeof tz_min[0] == NTZ && sizeof tz_dst == NTZ, "a time zone without its offset");
static int tz_custom(void) { int16_t m; memcpy(&m, &saved.x[137], 2); return m >= -840 && m <= 840 ? m : 0; }	// the typed offset, minutes (x[137..138])
static int tz_off(int z) { return z == TZ_CUSTOM ? tz_custom() : tz_min[z]; }		// a zone's standard offset from UTC, minutes
static void local_time(void);
static char *put_utc_off(char *p, int m)		// "UTC+5:45", "UTC-3", "UTC"
{
	p = put_s(p, "UTC"); if (!m) return p;
	*p++ = m < 0 ? '-' : '+'; if (m < 0) m = -m;
	p = put_u(p, (uint32_t)m / 60, 1, ' ');
	if (m % 60) { *p++ = ':'; p = put_u(p, (uint32_t)m % 60, 2, '0'); }
	*p = 0; return p;
}
static const char *const v_aprsf[] = { "144.390", "144.800", "145.175", "144.575", "144.640", "144.930", "145.570", "145.525", "145.825", "144.660", "144.620" };	// 1.1.3: N. America, Europe, Australia, NZ, Japan, Argentina, Brazil, Thailand; the satellites (ISS), with the path ARISS,WIDE2-1; Japan at 1200 baud; South Korea
static const uint32_t aprs_hz_of[] = { 144390000, 144800000, 145175000, 144575000, 144640000, 144930000, 145570000, 145525000, 145825000, 144660000, 144620000 };
static const char *const v_cbreg[] = { "US AM", "CEPT FM", "PL AM", "PL FM", "UK FM" };	// 1.1.3: CB receive (US/CEPT in AM, CEPT in FM, Poland, UK 27/81)
static const char *const v_showhide[] = { "On", "Off" };	// (shown / hidden)
static const char *const v_hours[] = { "12 h", "24 h" };
// DCS: the 104 standard codes (octal), normal then inverted: "023N" ... "754I"
static const uint16_t dcs_codes[104] = { 023, 025, 026, 031, 032, 036, 043, 047, 051, 053, 054, 065, 071, 072, 073, 074,
	0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145, 0152, 0155, 0156, 0162, 0165, 0172, 0174, 0205, 0212,
	0223, 0225, 0226, 0243, 0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265, 0266, 0271, 0274, 0306, 0311, 0315,
	0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371, 0411, 0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452,
	0454, 0455, 0462, 0464, 0465, 0466, 0503, 0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631,
	0632, 0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754 };
static char dcs_txt[209][6];
static const char *v_dcs[209];
static void dcs_names(void)
{
	v_dcs[0] = "Off";
	for (int i = 0; i < 208; i++) {
		uint16_t c = dcs_codes[i % 104];
		char *t = dcs_txt[i + 1];
		t[0] = (char)('0' + (c >> 6)); t[1] = (char)('0' + ((c >> 3) & 7)); t[2] = (char)('0' + (c & 7));
		t[3] = i < 104 ? 'N' : 'I'; t[4] = 0;
		v_dcs[i + 1] = t;
	}
}
static const char *const v_offs[] = { "Off", "+600k", "-600k", "+5M", "-5M", "+7.6M", "-7.6M", "+1.6M", "-1.6M", "+3M", "-3M", "+12M", "-12M", "Custom" };
static const int32_t offs_hz[] = { 0, 600000, -600000, 5000000, -5000000, 7600000, -7600000, 1600000, -1600000, 3000000, -3000000, 12000000, -12000000, 0 };
#define OFFS_CUSTOM 13
static int32_t custom_offs(void) { int32_t v; memcpy(&v, &saved.x[126], 4); return v == -1 ? 0 : v; }	// 1.1: a typed offset (x[126..129])
static uint32_t custom_tg(void) { uint32_t v; memcpy(&v, &saved.x[130], 4); return v == 0xFFFFFFFFu ? 0 : v; }	// 1.1: a typed talk group (x[130..133])
static int nument_want;		// 1.1: open the number entry (1 offset, 2 talk group) on the next tick
static const char *const v_tot[] = { "Off", "30 s", "1 min", "2 min", "3 min", "5 min" };
static const uint16_t tot_s[] = { 0, 30, 60, 120, 180, 300 };
static const char *const v_mic[] = { "0", "1", "2", "3", "4", "5", "6", "7" };	// stock's mic levels
static const uint8_t mic_db[] = { 7, 8, 9, 10, 11, 18, 19, 20 };		// their gains (stock's table at 0x030AEB60)
// EA7JRS (#76): the digital modes' own mic gain (or FM's), and the decoded voice's fixed gain with the AGC off
static const char *const v_micd[] = { "As FM", "0", "1", "2", "3", "4", "5", "6", "7" };
static const char *const v_drxg[] = { "0 dB", "+3 dB", "+6 dB", "+9 dB", "+12 dB", "-6 dB", "-3 dB" };
static const char *const v_hipow[] = { "Full", "5 W" };		// 1.5 (PR #86, EA7JRS): what High gives (Full as stock)
static const char *const v_fmrx[] = { "0 dB", "+3 dB", "+6 dB", "-6 dB", "-3 dB" };	// 1.5 (#76): FM receive gain
static const int8_t fmrx_db[] = { 0, 3, 6, -6, -3 };
static const char *const v_roglvl[] = { "High", "Mid", "Low" };	// 1.5 (Discord): how loud the roger tones go out
static const char *const v_txtfmt[] = { "Standard", "ETSI", "Motorola" };	// 1.5 (#75): the DMR text format sent (any is read)
static const int8_t drxg_db[] = { 0, 3, 6, 9, 12, -6, -3 };
static const char *const v_vox[] = { "Off", "1", "2", "3", "4", "5" };
static const char *const v_trunk[] = { "Off", "All calls", "My group" };
// EA7JRS (#66): roaming keeping your talk group; its level and wait; the DTMF dialer's lead-in (the first is the default)
static const char *const v_roam[] = { "Off", "On", "Keep TG" };
static const char *const v_roamlvl[] = { "-105 dBm", "-100 dBm", "-95 dBm", "-90 dBm", "-115 dBm", "-110 dBm" };
static const int8_t roamlvl_dbm[] = { -105, -100, -95, -90, -115, -110 };
static const char *const v_roamt[] = { "20 s", "30 s", "1 min", "2 min", "5 s", "10 s" };
static const uint16_t roamt_s[] = { 20, 30, 60, 120, 5, 10 };
static const char *const v_dtmflead[] = { "0.3 s", "0.5 s", "0.8 s", "1 s", "1.5 s", "2 s" };
static const uint16_t dtmflead_ms[] = { 300, 500, 800, 1000, 1500, 2000 };
static const char *const v_mdc[] = { "Off", "Start", "End", "Both" };
static const char *const v_mode[] = { "FM", "DMR", "NXDN", "P25", "NXDN96", "dPMR (RX)", "YSF", "M17", "D-STAR", "SSB (RX)", "AM (RX)" };	// 1.3: AM (receive, GitHub #35); 1.5: the receive-only ones say so (GitHub #75)
static const char *const v_cc[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15" };
static const char *const v_ts[] = { "TS 1", "TS 2" };
static const char *const v_tg[] = { "91", "93", "3100", "92", "95", "8", "9", "2", "310", "311", "9990", "9998", "Custom" };
static const uint32_t tg_ids[] = { 91, 93, 3100, 92, 95, 8, 9, 2, 310, 311, 9990, 9998, 0 };
#define TG_CUSTOM 12
#define TG_OF(v) ((v) == TG_CUSTOM ? custom_tg() : tg_ids[(v)])
enum { SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_TONE, SET_DCS, SET_CC, SET_TS, SET_TG, SET_POWER, SET_TOT, SET_ROGER, SET_BUSY, SET_MIC,
       SET_LIGHT, SET_GPS, SET_TZ, SET_HOURS, SET_VOX, SET_DECODE, SET_MDC, SET_PERMIT, SET_PORT, SET_TRUNK, SET_ROAM, SET_TEXTBG, SET_BOOTSND, SET_THEME, SET_AUTOLOCK, SET_PIN, SET_DLEVEL, SET_APO, SET_LATCH, SET_CALLCH, SET_SCANRES, SET_SCANBOOT, SET_BTRIM, SET_AUTOOFS, SET_WIDERX, SET_SHAREPOS, SET_SK2, SET_TRIM, SET_BRIGHT, SET_DIM, SET_ENDBEEP,
       SET_SCANALL, SET_PRIOW, SET_SAVER, SET_SLEEP, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_TALIAS, SET_SK1K, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, SET_WDOG,
       SET_APRSF, SET_CBREG, SET_ZWX, SET_ZOLD, SET_LED, SET_APATH, SET_RTONE, SET_RDCS, SET_CTCSSM, SET_DCSM, SET_REGION, SET_PAGEALERT, SET_PAGERMODE, SET_MICD, SET_DRXG, SET_ROAMLVL, SET_ROAMT, SET_DTMFLEAD, SET_HIPOW, SET_FMRXG, SET_ROGLVL, SET_DREPLY, SET_TXTFMT, SET_ABOUT, NSET };	// 1.2.1: the two receive rows	// 1.1.3: the four before About (saved at x[225..228])	// 1.3: APRS path and later rows at x[151..]
static setting_t settings[NSET] = {
	[SET_MODE] = { "Mode", IC_RADIO, C_BLUE, 11, v_mode, 0 },
	[SET_SQ] = { "Squelch", IC_SCOPE, C_BLUE, 10, v_sq, 4 },	// 1.1.3: 4 to start (2 before)
	[SET_STEP] = { "Step", IC_DUAL, C_GREEN, 5, v_step, 3 },
	[SET_BW] = { "Width", IC_SCOPE, C_TEAL, 2, v_bw, 1 },
	[SET_OFFS] = { "Offset", IC_REPEAT, C_ORANGE, 14, v_offs, 0 },
	// 1.2.1: a tone or code to listen for and one to send, each its own row, as on the UV-32 (one row did both)
	// Settings > FM has one row for each kind (SET_CTCSSM, SET_DCSM: On / Off); OK there opens that kind's own page
	[SET_TONE] = { "Transmit", IC_FM, C_PINK, 51, v_ctcss, 0 },
	[SET_DCS] = { "Transmit", IC_FM, C_PURPLE, 209, 0, 0 },
	[SET_RTONE] = { "Receive", IC_FM, C_PINK, 51, v_ctcss, 0 },
	[SET_RDCS] = { "Receive", IC_FM, C_PURPLE, 209, 0, 0 },
	[SET_CTCSSM] = { "CTCSS", IC_FM, C_PINK, 0, 0, 0 },
	[SET_DCSM] = { "DCS", IC_FM, C_PURPLE, 0, 0, 0 },
	[SET_CC] = { "Color code", IC_P25, C_BLUE, 16, v_cc, 1 },
	[SET_TS] = { "Timeslot", IC_DUAL, C_TEAL, 2, v_ts, 0 },
	[SET_TG] = { "Talkgroup", IC_CONTACTS, C_GREEN, 13, v_tg, 0 },
	[SET_POWER] = { "TX power", IC_REPEAT, C_RED, 3, v_pow, 0 },
	[SET_TOT] = { "TX limit", IC_RECENT, C_RED, 6, v_tot, 0 },
	[SET_ROGER] = { "Roger", IC_CHAT, C_GREEN, 5, v_roger, 0 },
	[SET_BUSY] = { "Busy lock", IC_RADIO, C_ORANGE, 2, v_onoff, 0 },
	[SET_MIC] = { "Mic TX", IC_CONTACTS, C_BLUE, 8, v_mic, 3 },	// EA7JRS (#76): RX or TX in the name (the digital ones are in DMR & digital)
	[SET_MICD] = { "Mic TX", IC_CONTACTS, C_BLUE, 9, v_micd, 0 },
	[SET_DRXG] = { "RX gain", IC_P25, C_BLUE, 7, v_drxg, 0 },
	[SET_LIGHT] = { "Backlight", IC_WEATHER, C_PURPLE, 5, v_light, 1 },
	[SET_GPS] = { "GPS", IC_GPS, C_BLUE, 2, v_onoff, 1 },
	[SET_TZ] = { "Time zone", IC_RECENT, C_ORANGE, NTZ, v_tz, 2 },
	[SET_HOURS] = { "Clock", IC_RECENT, C_TEAL, 2, v_hours, 0 },
	[SET_VOX] = { "VOX", IC_CONTACTS, C_GREEN, 6, v_vox, 0 },
	[SET_DECODE] = { "Decoders", IC_PAGER, C_PURPLE, 2, v_onoff, 0 },
	[SET_THEME] = { "Theme", IC_SETTINGS, C_PURPLE, 18, v_theme, 0 },	// 1.5: Outdoor (GitHub #75)
	[SET_AUTOLOCK] = { "Auto lock", IC_TOOLS, C_ORANGE, 5, v_alock, 0 },
	[SET_PIN] = { "Power-on PIN", IC_TOOLS, C_RED, 2, v_pin, 0 },
	[SET_DLEVEL] = { "RX AGC", IC_P25, C_BLUE, 2, v_dlevel, 0 },
	[SET_APO] = { "Auto off", IC_RECENT, C_GRAY, 5, v_apo, 0 },
	[SET_LATCH] = { "PTT latch", IC_RADIO, C_RED, 2, v_onoff, 0 },
	[SET_SCANRES] = { "Resume", IC_SCAN, C_RED, 3, v_scanres, 0 },
	[SET_SCANBOOT] = { "Scan at start", IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_BTRIM] = { "Battery trim", IC_TOOLS, C_GREEN, 7, v_btrim, 0 },
	[SET_ENDBEEP] = { "End beep", IC_FM, C_GREEN, 2, v_onoff, 0 },
	[SET_BRIGHT] = { "Brightness", IC_WEATHER, C_ORANGE, 4, v_bright, 0 },
	[SET_DIM] = { "When idle", IC_WEATHER, C_GRAY, 3, v_dimmode, 0 },
	[SET_SK2] = { "SK2 key", IC_RADIO, C_BLUE, 7, v_sk2, 0 },
	[SET_SCANALL] = { "Scan", IC_SCAN, C_RED, 3, v_scanall, 0 },
	[SET_PRIOW] = { "Priority ch.", IC_SCAN, C_ORANGE, 2, v_onoff, 0 },
	[SET_SAVER] = { "Battery saver", IC_TOOLS, C_GREEN, 2, v_onoff, 0 },
	[SET_SLEEP] = { "Sleep timer", IC_RECENT, C_PURPLE, 5, v_sleep, 0 },
	[SET_WDOG] = { "Watchdog", IC_TOOLS, C_RED, 2, v_onoff, 0 },
	[SET_WXALERT] = { "Weather alert", IC_WEATHER, C_ORANGE, 2, v_onoff, 0 },
	[SET_TRACK] = { "GPS track", IC_GPS, C_BLUE, 5, v_track, 0 },
	[SET_SATALARM] = { "Pass alarm", IC_SAT, C_ORANGE, 3, v_satalarm, 0 },
	[SET_TALIAS] = { "Send alias", IC_CONTACTS, C_GREEN, 2, v_onoff, 0 },
	[SET_SK1K] = { "SK1 key", IC_RADIO, C_BLUE, 16, v_keyact, 0 },
	[SET_SK1L] = { "SK1 hold", IC_RADIO, C_TEAL, 16, v_keyact, 0 },
	[SET_SK2L] = { "SK2 hold", IC_RADIO, C_TEAL, 16, v_keyact, 0 },
	[SET_P1L] = { "P1 hold", IC_RADIO, C_PURPLE, 16, v_keyact, 0 },
	[SET_P2L] = { "P2 hold", IC_RADIO, C_PURPLE, 16, v_keyact, 0 },
	[SET_TRIM] = { "Freq trim", IC_SCOPE, C_TEAL, 11, v_trim, 0 },
	[SET_SHAREPOS] = { "Share GPS", IC_GPS, C_GREEN, 2, v_onoff, 0 },
	[SET_WIDERX] = { "Wide receive", IC_SCOPE, C_PURPLE, 2, v_onoff, 0 },
	[SET_AUTOOFS] = { "Auto offset", IC_REPEAT, C_ORANGE, 2, v_onoff, 0 },
	[SET_CALLCH] = { "Call freq", IC_PHONE, C_GREEN, 4, v_callch, 0 },
	[SET_BOOTSND] = { "Start-up sound", IC_FM, C_PINK, 2, v_onrev, 0 },	// (kept as 0 = On: a new setting reads 0)
	[SET_TEXTBG] = { "Text alerts", IC_CHAT, C_PURPLE, 2, v_onoff, 0 },
	[SET_MDC] = { "MDC ID", IC_CHAT, C_ORANGE, 4, v_mdc, 0 },
	[SET_PERMIT] = { "Talk tone", IC_FM, C_TEAL, 2, v_onoff, 0 },
	[SET_PORT] = { "Cable", IC_RADIO, C_BLUE, PORT_N, port_names, 0 },
	[SET_TRUNK] = { "Trunking", IC_REPEAT, C_ORANGE, 3, v_trunk, 0 },
	[SET_ROAM] = { "Roaming", IC_REPEAT, C_TEAL, 3, v_roam, 0 },	// EA7JRS (#66): Off / On / Keep TG
	[SET_ROAMLVL] = { "Roam below", IC_REPEAT, C_TEAL, 6, v_roamlvl, 0 },	// EA7JRS (#66): the repeater counts as gone under this
	[SET_ROAMT] = { "Roam after", IC_REPEAT, C_TEAL, 6, v_roamt, 0 },	// and after this long
	[SET_DTMFLEAD] = { "DTMF lead-in", IC_FM, C_PINK, 6, v_dtmflead, 0 },	// the dialer's carrier before the first digit
	[SET_APRSF] = { "APRS", IC_APRS, C_GREEN, 11, v_aprsf, 0 },
	[SET_CBREG] = { "CB band", IC_RADIO, C_ORANGE, 5, v_cbreg, 0 },
	[SET_ZWX] = { "WaveX zone", IC_ZONES, C_TEAL, 2, v_showhide, 0 },
	[SET_ZOLD] = { "Old zones", IC_ZONES, C_GRAY, 2, v_showhide, 0 },
	[SET_LED] = { "LED", IC_WEATHER, C_GREEN, 4, v_led, 1 },
	[SET_APATH] = { "APRS path", IC_APRS, C_GREEN, 5, v_apath, 0 },
	[SET_REGION] = { "Region", IC_RADIO, C_TEAL, 4, v_region, 0 },	// (its byte, x[156], was the About row's, never written)
	[SET_PAGERMODE] = { "Pager mode", IC_PAGER, C_PURPLE, 3, v_pgmode, 0 },
	[SET_PAGEALERT] = { "Page alert", IC_PAGER, C_PURPLE, 3, v_pgalert, 0 },
	[SET_HIPOW] = { "High power", IC_REPEAT, C_RED, 2, v_hipow, 0 },	// 1.5 (PR #86): the PA's top as stock, or 5 W as rated (x[164])
	[SET_FMRXG] = { "RX gain", IC_FM, C_PINK, 5, v_fmrx, 0 },	// 1.5 (#76): the FM receive audio (x[165])
	[SET_ROGLVL] = { "Roger level", IC_CHAT, C_GREEN, 3, v_roglvl, 0 },	// 1.5: the roger tones' deviation (x[166])
	[SET_DREPLY] = { "DMR replies", IC_P25, C_PURPLE, 2, v_onrev, 0 },	// 1.5 (#75): answer private-call requests, checks, alerts, texts (x[167])
	[SET_TXTFMT] = { "Text format", IC_CHAT, C_PURPLE, 3, v_txtfmt, 0 },	// 1.5 (#75): DMR standard (UTF-16LE), ETSI (BE, as 1.4) or Motorola TMS texts (x[168])
	[SET_ABOUT] = { "About", IC_RADIO, C_GRAY, 0, 0, 0 },
};
// The IARU region for the band plan of what sends by itself: the one chosen, or (Auto) the one of the GPS position,
// of the last position known, or of the time zone chosen in Settings while there has been no position
static const uint8_t tz_region[] = { 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 1, 0 };
_Static_assert(sizeof tz_region == NTZ, "a time zone without its region");
static int ui_region(void)
{
	int v = settings[SET_REGION].v, z = settings[SET_TZ].v < NTZ ? settings[SET_TZ].v : 8;
	if (v >= 1 && v <= 3) return v;
	if (gps.fix) return region_of(gps.lat_e5, gps.lon_e5);
	if (saved.last_lat != 0x7FFFFFFF) return region_of(saved.last_lat, saved.last_lon);
	if (tz_region[z]) return tz_region[z];
	return tz_custom() <= -180 && tz_custom() >= -600 ? 2 : 1;	// a typed offset: the Americas, or the narrower plan
}
// 1.5 (Discord, Laurent): the region known for sure (Settings > Region set by hand, a GPS fix now or before), for the
// encryption check: a guess from the time zone keeps every region's amateur bands closed to it
static void region_update(void) { int v = settings[SET_REGION].v; radio_set_region(ui_region()); radio_region_sure((v >= 1 && v <= 3) || gps.fix || saved.last_lat != 0x7FFFFFFF); }
static void toast(const char *s);
static int vfo_clean(void); static void vfo_clean_note(int was);
static int restoring;
_Static_assert(NSET <= 102, "no room for another Settings row: x[151..187] is full");
static uint8_t *slot(int i) { return i < 19 ? &saved.v[i] : i < 28 ? &saved.x[32 + i] : i < 40 ? &saved.x[160 + i] : i < 65 ? &saved.x[165 + i] : &saved.x[86 + i]; }	// 1.3: rows 65 and up at x[151..187] (they ran into the waypoints at x[230..253])	// (x[200..204]: the PIN)	// where row i is kept (x[64..121] are taken)
// 1.5: the new features' few bytes, packed (saved.x has 41 left): x[41..50] and, from x[187] down, x[166..187]. The
// Settings rows take x[156..] going up (row 70 on), so a list kept from the top meets them last. A field is n bits from
// bit b of x[at] on (little-endian bit order)
static uint32_t xbits(int at, int b, int n) { uint32_t v = 0; for (int i = 0; i < n; i++, b++) v |= (uint32_t)(saved.x[at + b / 8] >> (b % 8) & 1u) << i; return v; }
static void xbits_set(int at, int b, int n, uint32_t v) { for (int i = 0; i < n; i++, b++) { uint8_t m = (uint8_t)(1u << (b % 8)); if (v >> i & 1u) saved.x[at + b / 8] |= m; else saved.x[at + b / 8] &= (uint8_t)~m; } }
// 1.5 (GitHub #67): Freq trim in 0.1 ppm steps. The row's own byte keeps the whole ppm as before (0, +1..+5, -5..-1:
// 1.4.1 reads it the same way), and the tenths, -9..+9, sit in x[50] bits 0-4. P1 / P2 step 0.1 ppm, -5.0..+5.0
static const int8_t trim_pp[11] = { 0, 1, 2, 3, 4, 5, -5, -4, -3, -2, -1 };
static int trim_tenths(void)
{
	int f = (int)xbits(50, 0, 5); if (f >= 16) f -= 32;
	if (f < -9 || f > 9) f = 0;
	int t = trim_pp[settings[SET_TRIM].v % 11] * 10 + f;
	return t < -50 ? -50 : t > 50 ? 50 : t;
}
static void trim_set(int t)
{
	t = t < -50 ? -50 : t > 50 ? 50 : t;
	int c = t / 10, f = t - c * 10;			// whole ppm toward zero, the tenths the same sign
	settings[SET_TRIM].v = (uint8_t)(c >= 0 ? c : 11 + c);
	xbits_set(50, 0, 5, (uint32_t)(f & 31));
}
#ifdef WAVEX_VOX
#define VOX_LEVEL settings[SET_VOX].v
#else
#define VOX_LEVEL 0			// 1.5: VOX is out of this build (a level kept from 1.4.1 does nothing)
#endif
static void analog_apply(void)
{
	radio_set_analog(settings[SET_DECODE].v, settings[SET_MDC].v, (uint16_t)(saved.x[0] << 8 | saved.x[1]),
			 VOX_LEVEL, settings[SET_PERMIT].v);
}
static void sleep11_set(int v);
static void settings_apply(int i)	// a row's value to the radio, and kept for the next power-on
{
	uint8_t v = settings[i].v;
	switch (i) {
	case SET_SQ: rv.sq = v; break;
	case SET_TZ: if (v == TZ_CUSTOM && !restoring) nument_want = 3; region_update(); break;	// 1.3: type the offset
	case SET_APRSF: radio_set_aprs_hz(aprs_hz_of[v < 11 ? v : 0]); break;	// 1.1.3
	case SET_APATH: aprs_set_path(v); break;	// 1.2
	case SET_REGION: region_update(); break;
	case SET_PAGERMODE: pager_mode = v; break;
	case SET_CBREG: rf_cb_fm(v == 1 || v == 3); break;
	case SET_ZOLD: radio_codeplug_hide(v); break;
	case SET_ZWX: radio_scan_zone0(!v); break;	// 1.3: a hidden WaveX zone is not scanned by "All zones"
	case SET_STEP: radio_set_step(step_hz[v]); break;
	case SET_BW: radio_set_wide(v); break;
	case SET_OFFS: radio_set_offset(v == OFFS_CUSTOM ? custom_offs() : offs_hz[v]); if (v == OFFS_CUSTOM && !restoring) nument_want = 1; break;
	case SET_SCANRES: radio_scan_mode(v); break;
	case SET_SCANALL: radio_set_scan_all(v); break;
	case SET_PRIOW: radio_set_prio_watch(v); break;
	case SET_SAVER: radio_set_saver(v); break;
	case SET_WXALERT: radio_set_wxalert(v); break;
	case SET_TRACK: { static const uint16_t ev[] = { 0, 10, 30, 60, 300 }; track_set(ev[v % 5]); break; }
	case SET_TALIAS: dmr_set_alias(v ? saved.call : ""); break;
	case SET_SLEEP: sleep11_set(v); break;
	case SET_WDOG: if (!restoring) { if (v) wd_start(); else wd_stop(); } break;
	case SET_BRIGHT: case SET_DIM: { static const uint8_t lv[] = { 100, 75, 50, 25 }; backlight_set(lv[settings[SET_BRIGHT].v % 4], 6, settings[SET_DIM].v == 2); backlight(1); break; }
	case SET_TRIM: rf_trim_tenths(trim_tenths()); break;	// 1.5 (#67): in 0.1 ppm
	case SET_WIDERX: rf_wide_rx(v); if (!restoring && v) toast("Up to 1300 MHz, receive only"); break;
	case SET_TONE: if (v || !settings[SET_DCS].v) radio_set_tone(ctcss[v]); break;
	case SET_DCS:
		if (v) radio_set_tone((uint16_t)(0x8000 | (v > 104 ? 0x4000 : 0) | dcs_codes[(v - 1) % 104]));
		else if (!settings[SET_TONE].v) radio_set_tone(0);
		break;
	case SET_RTONE: if (v || !settings[SET_RDCS].v) radio_set_rtone(ctcss[v]); break;
	case SET_RDCS:
		if (v) radio_set_rtone((uint16_t)(0x8000 | (v > 104 ? 0x4000 : 0) | dcs_codes[(v - 1) % 104]));
		else if (!settings[SET_RTONE].v) radio_set_rtone(0);
		break;
	case SET_MODE: case SET_CC: case SET_TS: case SET_TG:
		if (i == SET_TG && v == TG_CUSTOM && !restoring) nument_want = 2;
		if (!restoring || i == SET_TG)
			radio_set_dmr(settings[SET_MODE].v, settings[SET_CC].v, settings[SET_TS].v + 1, TG_OF(settings[SET_TG].v));
		// Mode is the VFO's: on a memory channel (which has its own mode) it moves to the VFO on that frequency
		if (!restoring && i == SET_MODE && !radio_is_vfo() && rf.hz) {
			vfo_clean();
			radio_vfo(rf.hz);
			toast("VFO on this frequency");
		}
		break;
	case SET_POWER: radio_set_power(v); break;
	case SET_TOT: radio_set_tot(tot_s[v]); break;
	case SET_ROGER: radio_set_roger(v); break;
	case SET_HIPOW: cal_set_high_full(v == 0); break;	// 1.5 (PR #86, EA7JRS): 0 Full (as stock), 1 5 W
	case SET_FMRXG: rf_fm_rx_db(fmrx_db[v % 5]); break;	// 1.5 (#76)
	case SET_ROGLVL: radio_set_roger_level(v); break;	// 1.5
	case SET_DREPLY: radio_dmr_replies(!v); break;		// 1.5 (#75): 0 = On
	case SET_TXTFMT: dmr_text_format(v % 3); break;		// 1.5 (#75)
	case SET_BUSY: radio_set_busylock(v); break;
	case SET_MIC: case SET_MICD: { int d = settings[SET_MICD].v % 9; radio_mic(mic_db[settings[SET_MIC].v % 8], d ? mic_db[d - 1] : 0xFF); break; }
	case SET_DRXG: voice_gain_db(drxg_db[v % 7]); break;
	case SET_GPS: gps_power(v); break;
	case SET_ROAM: case SET_ROAMLVL: case SET_ROAMT:	// EA7JRS (#66): it used to take effect only after Trunking was used
		radio_roam_set(settings[SET_ROAM].v, roamlvl_dbm[settings[SET_ROAMLVL].v % 6], roamt_s[settings[SET_ROAMT].v % 6] * 1000u);
		if (!restoring) settings_dirty();
		break;
	case SET_TRUNK:
		if (restoring) { settings[i].v = 0; break; }	// never on by itself at power-on: the channel decides
		{
			uint32_t tg = rv.mode == 2 ? radio_p25_tg() : (rv.mode == 3 || rv.mode == 4) ? (saved.nxdn_tg ? saved.nxdn_tg : 1) : rv.tg;
			radio_trunk_filter(v == 2 ? (uint16_t)tg : 0);
			if (!radio_trunk(v > 0)) { settings[i].v = 0; toast("Trunking: tune a DMR, NXDN or P25 control channel"); }
			else toast(v ? "Trunking: following calls from this control channel" : "Trunking off");
		}
		break;
	case SET_PORT: port_set_mode(v); if (!restoring) toast(v == PORT_HOTSPOT ? "Hotspot: start MMDVMHost / Pi-Star on the cable" : v == PORT_KISS ? "KISS TNC: APRS heard goes to the PC" : v == PORT_CAT ? "CAT on: hamlib model 2014" : v == PORT_NMEA ? "GPS sentences out of the cable" : "PC link: the WaveX PC page can connect"); break;
	case SET_VOX: case SET_DECODE: case SET_MDC: case SET_PERMIT: analog_apply(); break;
	case SET_THEME: gfx_theme(v == 8 ? (rv.hour >= 7 && rv.hour < 19 ? 3 : 0) : v == 9 ? 8 : v == 17 ? 15 : v >= 10 ? aprs_theme(v) : v); if (!restoring) theme_redraw = 1; break;	// Auto: Light by day, WaveX at night	// the whole screen in the new colours
	case SET_DLEVEL: voice_agc(v); break;
	case SET_PIN: if (v && !restoring) { pin_new = 1; pin_n = 0; screen = S_PIN; pin_draw(); return; } break;	// a new PIN first
	}
	if (settings[i].n) { *slot(i) = v; if (!restoring) settings_dirty(); }
}
static void settings_restore(void)	// at power-on: the saved values (if any) to every row
{
	dcs_names();
	settings[SET_DCS].values = settings[SET_RDCS].values = v_dcs;
	// 1.3: the rows from "APRS path" on were kept at x[230..], inside waypoint 1 (x[254] 3: moved). 1.2 had one row
	// there, the 1.2.1 test builds five. If nothing but those rows is in waypoint 1, it is emptied again.
	if (saved.x[254] < 3 && saved.v[0] != 0xFF) {
		static const uint8_t moved[5] = { SET_APATH, SET_RTONE, SET_RDCS, SET_CTCSSM, SET_DCSM };
		int n = saved.x[254] == 2 ? 5 : 1, only_rows = 1;
		for (int k = 0; k < 8; k++) {
			uint8_t v = saved.x[230 + k];
			if (k < n && v < settings[moved[k]].n) *slot(moved[k]) = v;
			else if (v) only_rows = 0;
		}
		if (only_rows) memset(&saved.x[230], 0, 8);
		settings_dirty();
	}
	if (saved.v[0] != 0xFF)
		for (int i = 0; i < NSET; i++) if (settings[i].n && *slot(i) < settings[i].n) settings[i].v = *slot(i);
	settings[SET_SLEEP].v = 0;			// the sleep timer starts off at every power-on
	// 1.1.3: squelch 4 is the start now (2 before, and the level counts from this radio's quiet reading since 1.1.3):
	// a radio still on the old start moves up once (x[254] 1: done)
	if (saved.v[0] != 0xFF && saved.x[254] < 1) { if (settings[SET_SQ].v == 2) settings[SET_SQ].v = 4; saved.x[254] = 1; *slot(SET_SQ) = settings[SET_SQ].v; settings_dirty(); }
	// 1.2.1: a radio that had one tone or code for both ways keeps listening for it (x[254] 2: done); a new radio starts
	// with nothing to move
	if (saved.x[254] < 2) {
		if (saved.v[0] != 0xFF) {
			settings[SET_RTONE].v = settings[SET_TONE].v; settings[SET_RDCS].v = settings[SET_DCS].v;
			*slot(SET_RTONE) = settings[SET_RTONE].v; *slot(SET_RDCS) = settings[SET_RDCS].v; settings_dirty();
		}
		saved.x[254] = 2;
	}
	if (saved.x[254] < 3) saved.x[254] = 3;
#ifndef WAVEX_VOX
	// 1.5: VOX is out of this build: a level kept from 1.4.1 is cleared, so a later build with VOX starts it Off (a
	// feature that transmits by itself starts Off)
	if (settings[SET_VOX].v) { settings[SET_VOX].v = 0; *slot(SET_VOX) = 0; settings_dirty(); }
#endif
	restoring = 1;
	for (int i = 0; i < NSET; i++) if (i != SET_GPS) settings_apply(i);
	restoring = 0;
}
int ui_wake_on_signal(void) { return settings[SET_DIM].v == 1; }
int ui_led_mode(void) { return settings[SET_LED].v; }
// What the LED's All setting shows (led.h): bit 1 an emergency (yours, one received until a key, a weather alert), bit 2
// something unread (an APRS message, a text, a page: until its app is opened)
static uint8_t led_unread, led_emerg_rx;	// led_unread: 1 APRS, 2 text, 4 page
int ui_led_flags(void) { return (aprs_emergency_on() || led_emerg_rx || radio_wx_alert() ? 1 : 0) | (led_unread ? 2 : 0); }	// 1.2: 0 off, 1 receive green / transmit red, 2 and a blink every 5 s while the screen is dim
static int page_wake, page_snd;
int ui_page_wake(void) { int w = page_wake; page_wake = 0; return w; }	// a page came in: main.c lights the screen
uint32_t ui_backlight_ms(void) { static const uint32_t ms[] = { 10000, 30000, 60000, 300000, 0 }; return ms[settings[SET_LIGHT].v]; }
int ui_watchdog_on(void) { return settings[SET_WDOG].v; }
uint32_t ui_apo_ms(void) { static const uint32_t a[] = { 0, 1800000, 3600000, 7200000, 14400000 }; return a[settings[SET_APO].v % 5]; }
int ui_batt_trim_mv(void) { static const int16_t t[] = { 0, 100, 200, 300, -300, -200, -100 }; return t[settings[SET_BTRIM].v % 7]; }
int ui_boot_sound(void) { return settings[SET_BOOTSND].v == 0; }
int ui_gps_on(void) { return settings[SET_GPS].v; }

// ---- status bar: time left; GPS, signal bars and battery right ----
static void time_text(char *t)
{
	static const char none[] = "--:--";	// no time from the GPS yet: don't show a made-up one
	if (!time_known) { strcpy(t, none); return; }
	int h = rv.hour;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(t, (uint32_t)h, 1, ' ');
	*p++ = ':';
	put_u(p, rv.minute, 2, '0');
}

static int key_lock, raw_key, lock_fired;
int ui_key_locked(void) { return key_lock; }	// (tests)	// hold Back on the home screen for 1.5 s: the keys lock (PTT still works)
static void status_bar(void)
{
	char t[80];
	time_text(t);
	// issue #74: the clock (and LOCKED) in one go, not cleared first: it changes every minute. 1.5: VOX when it listens
	// (green; red while it transmits), as the UV-32's top bar has it
	gfx_item_t it[3] = { { &f_med, 10, 0, C_TEXT, t } };
	int n = 1, x = 74;
#ifdef WAVEX_VOX
	if (radio_vox_on()) { it[n++] = (gfx_item_t){ &f_tiny, x, 4, rv.vox ? C_RED : C_GREEN, "VOX" }; x += gfx_text_w(&f_tiny, "VOX") + 5; }
#endif
	if (key_lock) it[n++] = (gfx_item_t){ &f_tiny, x, 4, C_ORANGE, x > 74 ? "LOCK" : "LOCKED" };
	gfx_text_panel(0, 0, 134, 22, C_BG, it, n);
	// the GPS pin, the signal bars and the battery: made a row at a time and written once (a battery drawn as an outline
	// and then its inside blinked each minute)
	int gps_on = ui_gps_on(), w = rv.battery * 20 / 100, bx = 184 - 134, by = 5;
	if (w < 3) w = 3;
	color_t pin = gps.fix ? C_GREEN : C_DIM, lev = rv.battery > 20 ? C_TEXT : C_RED;
	for (int y = 0; y < 22; y++) {
		color_t row[SAFE_W - 134], tmp[26];
		for (int k = 0; k < SAFE_W - 134; k++) row[k] = C_BG;
		if (gps_on && y >= 3 && y < 3 + ICON_SMALL) {
			const uint8_t *m = icons_small[IC_GPS] + (y - 3) * ((ICON_SMALL + 1) / 2);
			for (int k = 0; k < ICON_SMALL; k++) { uint8_t v = m[k / 2]; row[k] = gfx_blend(pin, C_BG, (k & 1) ? (v & 15) : (v >> 4)); }
		}
		for (int i = 0; i < 4; i++) {		// the signal: four bars, round by a pixel
			int top = 15 - i * 3, hh = 4 + i * 3;
			if (y < top || y >= top + hh) continue;
			int e = y - top < hh - 1 - (y - top) ? y - top : hh - 1 - (y - top);
			gfx_round_row(tmp, 4, 1, e < 1 ? e : 1, rv.level > i * 3 ? C_TEXT : C_SEP, C_BG);
			for (int k = 0; k < 4; k++) row[22 + i * 6 + k] = tmp[k];
		}
		if (y >= by && y < by + 13) {	// the battery: outline, inside, level
			int e = y - by < by + 12 - y ? y - by : by + 12 - y;
			gfx_round_row(tmp, 26, 4, e, C_DIM, C_BG);
			for (int k = 0; k < 26; k++) row[bx + k] = tmp[k];
			if (y >= by + 1 && y < by + 12) {
				int ei = y - by - 1 < by + 11 - y ? y - by - 1 : by + 11 - y;
				gfx_round_row(tmp, 24, 3, ei, C_BG, C_DIM);
				for (int k = 0; k < 24; k++) row[bx + 1 + k] = tmp[k];
			}
			if (rv.battery_mv && y >= by + 3 && y < by + 10) {	// no reading yet: an empty outline
				int el = y - by - 3 < by + 9 - y ? y - by - 3 : by + 9 - y;
				gfx_round_row(tmp, w, 2, el, lev, C_BG);
				for (int k = 0; k < w; k++) row[bx + 3 + k] = tmp[k];
			}
			if (y >= by + 4 && y < by + 9) row[bx + 26] = row[bx + 27] = C_DIM;
		}
		gfx_row(134, y, row, SAFE_W - 134);
	}
}

// 1.5 (Discord: white on the teal "CH" note and on the yellow-orange SQ pill was hard to read): the word on a coloured
// pill or note is black on the light colours (orange, green, yellow, teal, cyan, grey) and white on the dark ones (red,
// blue, purple, pink). The APRS+ themes keep white: they change the fixed colours to their own scale (darker ones on the
// light theme, the text colour on the night ones), and white is what reads on those
static color_t ink_on(color_t c)
{
	if (gfx_out_mode) return C_WHITE;
	unsigned r = (unsigned)(c >> 11) << 3, g = (unsigned)((c >> 5) & 63) << 2, b = (unsigned)(c & 31) << 3;
	return (77 * r + 150 * g + 29 * b) >> 8 > 140 ? RGB(0, 0, 0) : C_WHITE;
}
static void toast_c(const char *s, color_t c)	// a toast in a colour (the mode button: the mode's own)
{
	// 1.3: a message too long for one line of the small type goes on two lines of the tiny one (it was cut off at both ends)
	char l1[80], l2[80];
	strncpy(l1, s, 79); l1[79] = 0; l2[0] = 0;
	int home = screen == S_HOME, room = home ? 196 : SAFE_W - 24;
	const font_t *f = gfx_text_w(&f_med, l1) <= room ? &f_med : &f_small;
	char *nl = 0;				// (two lines as written: "...\n...")
	for (char *q = l1; *q; q++) if (*q == '\n') { nl = q; break; }
	if (nl) { strcpy(l2, nl + 1); *nl = 0; f = &f_tiny; }
	else if (gfx_text_w(f, l1) > room) {
		int n = (int)strlen(l1), best = -1, bd = 999;
		for (int i = 1; i < n - 1; i++) if (l1[i] == ' ') { int d = i > n / 2 ? i - n / 2 : n / 2 - i; if (d < bd) { bd = d; best = i; } }
		f = &f_tiny;
		if (best > 0 && gfx_text_w(f, l1) > room) { strcpy(l2, l1 + best + 1); l1[best] = 0; }
	}
	color_t fg = c == C_GROUP ? C_TEXT : ink_on(c);	// 1.5: black on the light colours (ink_on)
	toast_ms = l2[0] ? 2500 : 1500;		// two lines take longer to read
	if (home) {			// home: the message takes the place of the GPS card for a moment
		gfx_round(4, 274, 212, 32, 12, c, C_BG);
		if (l2[0]) { gfx_text_c(f, SAFE_W / 2, 275, l1, fg, c); gfx_text_c(f, SAFE_W / 2, 290, l2, fg, c); }
		else gfx_text_c(f, SAFE_W / 2, f == &f_med ? 278 : f == &f_small ? 280 : 283, l1, fg, c);
		return;
	}
	// elsewhere: over the hint line at the bottom, below the lists and cards
	int w1 = gfx_text_w(f, l1), w2 = l2[0] ? gfx_text_w(f, l2) : 0, w = (w1 > w2 ? w1 : w2) + (f == &f_med ? 28 : 24);
	if (w > SAFE_W) w = SAFE_W;
	if (l2[0]) {
		gfx_round(SAFE_W / 2 - w / 2, 275, w, 33, 14, c, C_BG);
		gfx_text_c(f, SAFE_W / 2, 276, l1, fg, c); gfx_text_c(f, SAFE_W / 2, 291, l2, fg, c);
		return;
	}
	gfx_round(SAFE_W / 2 - w / 2, 277, w, 30, 15, c, C_BG);
	gfx_text_c(f, SAFE_W / 2, f == &f_med ? 280 : f == &f_small ? 283 : 285, l1, fg, c);
}
static void toast(const char *s) { toast_c(s, C_GROUP); }
void ui_toast(const char *s) { toast(s); }
// 1.3.1: what the PC is doing over the cable (the Channel Manager, the website's pages), on the whole screen: what it
// is, a bar and "n of m", "Keep the cable in"; then a page that says it is done, for a few seconds or until a key.
// The screen it was on comes back after. Kept lit meanwhile (main.c, ui_pc_active). Not over the power-on PIN.
static uint32_t pc_note_at, pc_fin_at;
static int pc_prev = S_HOME, pc_fin, pc_settings;
static char pc_title[48];
static int pc_has(const char *s, const char *w)	// w somewhere in s
{
	for (; *s; s++) { const char *a = s, *b = w; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return 1; }
	return 0;
}
int ui_pc_active(void) { return screen == S_PC || (pc_note_at && millis() - pc_note_at < 3000u); }
static int pc_icon(const char *w)
{
	return pc_has(w, "ettings") ? IC_SETTINGS : pc_has(w, "IDs") ? IC_CONTACTS : pc_has(w, "epeaters") ? IC_REPEAT
	     : pc_has(w, "atellites") ? IC_SAT : pc_has(w, "icture") ? IC_IMAGE : pc_has(w, "GPS") ? IC_GPS : IC_ZONES;
}
static void pc_text_c(int y, const char *t, int big, color_t fg)	// centred, the largest type that fits the width
{
	const font_t *f = big && gfx_text_w(&f_big, t) <= SAFE_W - 16 ? &f_big : gfx_text_w(&f_med, t) <= SAFE_W - 16 ? &f_med : &f_small;
	gfx_text_c(f, SAFE_W / 2, f == &f_big ? y : f == &f_med ? y + 4 : y + 7, t, fg, C_BG);
}
static void pc_bar(uint32_t done, uint32_t total)
{
	char t[24], *p;
	gfx_fill(0, 196, SAFE_W, 44, C_BG);
	if (!total) return;
	uint32_t w = done >= total ? 196u : 196u * done / total;
	gfx_round(22, 198, 196, 14, 7, C_CARD, C_BG);
	if (w >= 14) gfx_round(22, 198, (int)w, 14, 7, C_TEAL, C_CARD);
	p = put_u(t, done, 1, ' '); p = put_s(p, " of "); put_u(p, total, 1, ' ');
	gfx_text_c(&f_small, SAFE_W / 2, 218, t, C_DIM, C_BG);
}
static void pc_draw(uint32_t done, uint32_t total)
{
	color_t c = pc_fin ? (pc_has(pc_title, "failed") ? C_RED : C_GREEN) : C_TEAL;
	char l1[48], *nl = 0; strcpy(l1, pc_title); for (char *q = l1; *q; q++) if (*q == '\n') { nl = q; *q = 0; break; }
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_text_c(&f_med, SAFE_W / 2, 34, pc_fin ? "PC link: done" : "PC link", C_DIM, C_BG);
	gfx_round(83, 70, 54, 54, 14, c, C_BG);
	gfx_icon(95, 82, icons[pc_icon(pc_title)], ICON_SIZE, C_WHITE, c);
	pc_text_c(136, l1, 1, C_TEXT);
	if (nl) pc_text_c(170, nl + 1, 0, pc_fin ? C_GREEN : C_TEXT);
	if (!pc_fin) {
		pc_bar(done, total);
		gfx_text_c(&f_small, SAFE_W / 2, 262, "Keep the cable in", C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 284, "and the radio on until it is done", C_DIM, C_BG);
	} else gfx_text_c(&f_tiny, SAFE_W / 2, 290, "Any key: back", C_DIM, C_BG);
}
static void pc_leave(void)
{
	if (screen != S_PC) return;
	screen = pc_prev; pc_fin = 0; pc_title[0] = 0;
	ui_redraw();
}
void ui_pc_note(const char *what, uint32_t done, uint32_t total, int fin)
{
	static uint32_t drawn;
	char t[48];
	if (screen == S_PIN) return;				// (locked: the PIN screen stays)
	strncpy(t, what, sizeof t - 1); t[sizeof t - 1] = 0;
	if (t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 32);	// "writing channels" -> "Writing channels"
	uint32_t now = millis(); pc_note_at = now ? now : 1;
	if (screen != S_PC) { pc_prev = screen; screen = S_PC; pc_title[0] = 0; }
	if (fin) { pc_fin = 1; pc_fin_at = pc_note_at; pc_settings = pc_has(t, "off and on"); strcpy(pc_title, t); pc_draw(0, 0); return; }
	if (pc_fin || strcmp(t, pc_title)) { pc_fin = 0; strcpy(pc_title, t); pc_draw(done, total); drawn = pc_note_at; return; }
	if (drawn && pc_note_at - drawn < 150u) return;		// the same job: the bar only, at most every 150 ms
	drawn = pc_note_at; pc_bar(done, total);
}
static void pc_tick(void)			// from ui_tick: back to the screen it was on
{
	if (screen != S_PC) return;
	uint32_t now = millis();
	if (pc_fin ? now - pc_fin_at > (pc_settings ? 15000u : 4000u) : now - pc_note_at > 3000u) pc_leave();
}

// ---- pills: home_pills (1.1.3: the row fits itself to the card) ----

// ---- home ----
#define CARD_X	4
#define CARD_W	212
#define HOME_Y	28
#define NAME_Y	(HOME_Y + 8)
#define FREQ_Y	(HOME_Y + 30)
#define CHIP_Y	(HOME_Y + 86)
#define METER_Y	(HOME_Y + 122)
#define INFO_Y	(HOME_Y + 142)
#define CARD_H	166
#define B_Y	(HOME_Y + CARD_H + 8)
#define G_Y	(B_Y + 72)

// issue #74: the home screen's parts are drawn in place, never cleared first (a clear and then the text shows on the
// panel as a blink). The cards themselves only on a full drawing
static int home_full;
static void home_name(void)
{
	char t[80];
	if (rv.dual == 2) { char *p = put_s(t, "B: "); put_s(p, rv.b_name); }
	else if (fm_on) put_s(t, "FM RADIO ON");
	else put_s(t, rv.tx ? (rv.vox ? "VOX TX" : "TX") : rv.ch ? rv.name : "VFO");	// 1.2: VOX says it keyed (Discord)
	gfx_text_box(&f_med, 14, NAME_Y, 180, 22, 0, 0, t, rv.tx ? C_RED : rv.dual == 2 ? C_ORANGE : fm_on ? C_PINK : C_TEXT, C_CARD);
	gfx_round(194, NAME_Y + 5, 12, 12, 6, rv.tx ? C_RED : rv.rx ? C_GREEN : C_CARD, C_CARD);
}

static void home_freq(void)
{
	char t[80];
	if (chn_entry[0]) {		// 1.1.3: typing a channel number: "CH" small, the digits big (the frequency font is digits only)
		int x = 44 + gfx_text_w(&f_freq, chn_entry);
		gfx_item_t it[3] = { { &f_small, 12, FREQ_Y + 19, C_DIM, "CH" }, { &f_freq, 44, FREQ_Y, C_CYAN, chn_entry }, { &f_tiny, (int16_t)(x + 8), FREQ_Y + 24, C_DIM, "OK: go  *: MHz" } };
		gfx_text_panel(10, FREQ_Y, 206, 46, C_CARD, it, 3);
		return;
	} else if (entry[0]) {		// typing: "146.5--" with dashes for the digits still to come
		char *p = t;
		int n = (int)strlen(entry);
		for (int i = 0; i < 7; i++) { if (i == (entry_big ? 4 : 3)) *p++ = '.'; *p++ = i < n ? entry[i] : '-'; }
		*p = 0;
	} else put_freq(t, rv.tx ? rv.tx_hz : rv.dual == 2 ? rv.b_hz : rv.hz, 4);
	int x = 12 + gfx_text_w(&f_freq, t);
	gfx_item_t it[2] = { { &f_freq, 12, FREQ_Y, rv.tx ? C_RED : entry[0] ? C_CYAN : C_TEXT, t }, { &f_small, (int16_t)(x + 5), FREQ_Y + 19, C_DIM, "MHz" } };
	gfx_text_panel(10, FREQ_Y, 206, 46, C_CARD, it, x + 5 + gfx_text_w(&f_small, "MHz") <= 214 ? 2 : 1);	// (typing: the dashes are wide)
}

static int side_b_now(void) { return saved.x[150] == 1; }	// 1.1.2: side B in use (A/B, see ab_swap)
// 1.1.3: the row fits the card whatever it shows (B, SCAN, MON, NXDN96, D-STAR...): the roomiest layout that fits,
// then less padding, the mode in the small font, every pill in it, tighter still, and last short names (NX96, DSTAR,
// SQ4). In test1 NXDN96 and D-STAR ran off the card's edge
static const char *mode_brief(const char *s) { return !strcmp(s, "NXDN96") ? "NX96" : !strcmp(s, "D-STAR") ? "DSTAR" : s; }
static int pill_w(const font_t *f, const char *s, int pad) { int w = gfx_text_w(f, s) + 2 * pad; return w < 28 ? 28 : w; }
static int pill_at(int x, const char *s, color_t c, const font_t *f, int pad)
{
	int w = pill_w(f, s, pad);
	gfx_item_t it = { f, (int16_t)(x + (w - gfx_text_w(f, s)) / 2), (int16_t)(CHIP_Y + (f == &f_pill ? 4 : 5)), ink_on(c), s };	// 1.5: black on the light pills (Discord)
	gfx_text_round(x, CHIP_Y, w, 28, 14, c, C_CARD, &it, 1);	// the pill and its word in one go (issue #74)
	return x + w;
}
static void home_pills(void)
{
	char ch[80], sq[80], sq2[80], *p;
	// 1.1.3: the side in use always shows, in a red pill of its own ("A" from the start, not "CH" until * was used)
	if (rv.scan) put_s(ch, "SCAN");
	else if (rv.ch) put_u(ch, rv.ch, 3, '0'); else put_s(ch, "VFO");
	if (radio_monitoring()) { put_s(sq, "MON"); put_s(sq2, "MON"); }
	else { p = put_s(sq, "SQ "); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); p = put_s(sq2, "SQ"); put_u(p, (uint32_t)radio_sq_now(), 1, '0'); }	// the channel's own squelch
	const char *lab[4] = { side_b_now() ? "B" : "A", ch, sq, rv.am ? "AM" : mode_name(rv.mode) };
	const color_t col[4] = { C_RED, rv.scan ? C_RED : C_BLUE, C_ORANGE, rv.am ? C_YELLOW : mode_color(rv.mode) };
	static const struct { uint8_t small, mode_small, pad, gap, brief; } lay[] = {
		{ 0, 0, 8, 5, 0 }, { 0, 0, 6, 4, 0 }, { 0, 1, 6, 4, 0 }, { 1, 1, 5, 4, 0 }, { 1, 1, 4, 3, 0 }, { 1, 1, 4, 3, 1 } };
	enum { NLAY = sizeof lay / sizeof lay[0], RIGHT = 210 };
	int k = 0;
	const char *t[4];
	for (; k < NLAY; k++) {
		t[0] = lab[0]; t[1] = lab[1]; t[2] = lay[k].brief ? sq2 : lab[2]; t[3] = lay[k].brief ? mode_brief(lab[3]) : lab[3];
		int x = 12;
		for (int i = 0; i < 4; i++) x += pill_w(lay[k].small || (i == 3 && lay[k].mode_small) ? &f_small : &f_pill, t[i], lay[k].pad) + (i < 3 ? lay[k].gap : 0);
		if (x <= RIGHT) break;
	}
	if (k == NLAY) k = NLAY - 1;
	int x = 12;
	gfx_fill(10, CHIP_Y, 2, 28, C_CARD);		// issue #74: only the gaps between the pills are filled, not the whole row
	for (int i = 0; i < 4; i++) { x = pill_at(x, t[i], col[i], lay[k].small || (i == 3 && lay[k].mode_small) ? &f_small : &f_pill, lay[k].pad); gfx_fill(x, CHIP_Y, lay[k].gap, 28, C_CARD); x += lay[k].gap; }
	const font_t *fd = lay[k].small ? &f_small : &f_pill;
	if (rv.dual && x + pill_w(fd, "DW", lay[k].pad) <= RIGHT) x = pill_at(x, "DW", C_TEAL, fd, lay[k].pad);
	if (x < 214) gfx_fill(x, CHIP_Y, 214 - x, 28, C_CARD);
}

// APRS+: the S-meter of the APRS LoRa+ project: nine S segments and six above S9 (+10 to +60 dB, taller), each in its own
// colour from blue through green and yellow to red, a white tick at S9, the unlit ones faintly tinted so the scale shows,
// and the scale's numbers under it. S9 is -93 dBm (IARU, above 30 MHz), 6 dB a point.
static const color_t s_col[15] = {
	RGB(0x4F, 0xC3, 0xE0), RGB(0x52, 0xD4, 0xC0), RGB(0x5B, 0xDF, 0xA0), RGB(0x72, 0xE6, 0x88), RGB(0x96, 0xEA, 0x74),
	RGB(0xD4, 0xE6, 0x50), RGB(0xF2, 0xDE, 0x3E), RGB(0xFF, 0xCF, 0x33), RGB(0xFF, 0x9A, 0x2E),
	RGB(0xFF, 0x5A, 0x3C), RGB(0xFF, 0x46, 0x36), RGB(0xFF, 0x3A, 0x33), RGB(0xFF, 0x30, 0x30), RGB(0xFF, 0x2A, 0x2A), RGB(0xFF, 0x24, 0x24),
};
static int s_seg_x(int i) { return 13 + i * 12 + (i >= 9 ? 10 : 0); }
static void tiny_num(int x, int y, const char *s, color_t c)	// 3 x 5 pixel digits and '+', for the meter's scale
{
	static const uint16_t g[11] = { 075557, 026222, 071747, 071717, 055711, 074717, 074757, 071122, 075757, 075717, 002720 };
	for (; *s; s++, x += 4) {
		uint16_t b = g[*s == '+' ? 10 : *s - '0'];
		for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++) if (b >> (14 - 3 * r - k) & 1) gfx_fill(x + k, y + r, 1, 1, c);
	}
}
// EA7JRS (#76): transmitting FM, the meter shows the microphone (the FD6818's mic amplitude, 6 dB a segment) in the
// S-meter's colours, so you can see when you are too loud; -1: not FM, the power level as before. 1.5 (#76): the
// digital modes too, from the loudest mic sample of the last 100 ms (the samples the vocoder gets, 6 dB a segment)
static int mic_seg = -1;
static int mic_seg_now(void)
{
	int v = rv.tx && rv.mode ? c7_mic_peak() : rf_mic_level();
	if (!rv.tx) c7_mic_peak();
	if (v < 0 || !rv.tx || (rv.mode && radio_sending_data())) return -1;
	int n = 0; while (v) { n++; v >>= 1; }
	return n > 15 ? 15 : n;
}
static void home_meter(void)
{
	int lv = rv.tx ? (mic_seg >= 0 ? mic_seg : 5 + 5 * settings[SET_POWER].v) : rv.level;	// transmitting: the power level in red (FM: the mic, EA7JRS #76)
	if (home_full) gfx_fill(10, METER_Y - 2, 204, 21, C_CARD);	// the segments are drawn over what they were
	for (int i = 0; i < 15; i++) {
		color_t c = rv.tx ? (mic_seg >= 0 ? s_col[i] : C_RED) : rv.blocked ? C_DIM : s_col[i];	// 1.3: grey: a signal the tone or code keeps muted
		if (i >= lv) c = gfx_blend(c, C_CARD, 2);
		int h = i < 9 ? 9 : 12;
		gfx_round(s_seg_x(i), METER_Y + 10 - h, 10, h, 2, c, C_CARD);
	}
	if (!home_full) return;			// the scale does not change
	gfx_fill(s_seg_x(9) - 6, METER_Y - 2, 2, 12, C_TEXT);		// the step from S9 to the dB above it
	static const char *const lab[8] = { "1", "3", "5", "7", "9", "+20", "+40", "+60" };
	static const uint8_t at[8] = { 0, 2, 4, 6, 8, 10, 12, 14 };
	for (int i = 0; i < 8; i++) tiny_num(s_seg_x(at[i]) + (i < 5 ? 3 : -1), METER_Y + 13, lab[i], i == 4 ? s_col[8] : C_DIM);
}

static void home_info(void)
{
	char t[80], l[24], *p;		// 1.3: room for the longest line (24 was 2 short for "FM W  RX only  tx  T103.5": the radio crashed)
	int s = rv.level > 9 ? 9 : rv.level;
	if (rv.tx) { p = put_s(t, "TX "); p = put_s(p, v_pow[settings[SET_POWER].v]); p = put_s(p, "  "); p = put_u(p, radio_tx_seconds(), 1, ' '); put_s(p, " s"); }
	else {
		p = put_s(t, "S"); p = put_u(p, (uint32_t)s, 1, '0');
		if (rv.level > 9) { p = put_s(p, "+"); p = put_u(p, (uint32_t)(rv.level - 9) * 10, 2, '0'); }
	}
	strncpy(l, t, sizeof l - 1); l[sizeof l - 1] = 0;
	color_t lc = rv.tx ? C_RED : rv.blocked ? C_ORANGE : rv.level ? s_col[(rv.level > 15 ? 15 : rv.level) - 1] : C_DIM;	// APRS+: the reading in its segment's colour
	p = t;
	if (rv.mode == 1) { p = put_s(p, "TS"); p = put_u(p, rv.ts, 1, '0'); p = put_s(p, " CC"); put_u(p, rv.cc, 1, '0'); }
	else if (rv.mode == 2) { static const char hx[] = "0123456789ABCDEF"; p = put_s(p, "NAC ");
		*p++ = hx[(rv.nac >> 8) & 15]; *p++ = hx[(rv.nac >> 4) & 15]; *p++ = hx[rv.nac & 15]; *p = 0; }
	else if (rv.am) put_s(p, rv.hz < 30000000 ? "AM  CB, RX only" : rv.hz >= 108000000 && rv.hz < 137000000 ? "AM air band" : "AM  RX only");
	else if (rv.mode == 3) put_s(p, "NXDN 4800");
	else if (rv.mode == 4) put_s(p, "NXDN 9600");
	else if (rv.mode == 5) put_s(p, "dPMR 4800");
	else if (rv.mode == 6) { p = put_s(p, "YSF  DG-ID "); put_u(p, ysf.dgid, 1, ' '); }
	else if (rv.mode == 7) put_s(p, "M17 4800");
	else if (rv.mode == 8) put_s(p, "D-STAR DV");
	else if (rv.mode == 9) put_s(p, "SSB  RX only");
	else {
		if (rv.blocked) p = put_s(p, rv.tone & 0x8000 ? "no code" : "no tone");	// 1.3: a signal muted for want of this tone or code
		else {
			p = put_s(p, rv.wide ? "FM W" : "FM N");
			if (!rv.tx_hz) p = put_s(p, "  RX only"); else if (rv.tx_hz != rv.hz) p = put_s(p, rv.tx_hz > rv.hz ? " +" : " -");
		}
		// 1.2.1: what is listened for; with nothing to listen for (or while talking) what is sent, marked "tx"
		uint16_t tn = rv.tx || !rv.tone ? radio_tx_tone() : rv.tone;
		if (!rv.tx_hz && !rv.tone) tn = 0;	// 1.3: a receive-only channel sends nothing: its transmit tone is not shown
		if (tn && !rv.tx && !rv.tone) p = put_s(p, "  tx");
		if (tn & 0x8000) { p = put_s(p, "  D"); *p++ = (char)('0' + ((tn >> 6) & 7)); *p++ = (char)('0' + ((tn >> 3) & 7)); *p++ = (char)('0' + (tn & 7)); *p++ = tn & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (tn) { p = put_s(p, "  T"); p = put_fix(p, tn, 1); }
	}
	gfx_item_t it[2] = { { &f_small, 14, INFO_Y, lc, l }, { &f_small, (int16_t)(206 - gfx_text_w(&f_small, t)), INFO_Y, C_DIM, t } };
	gfx_text_panel(10, INFO_Y, 204, 18, C_CARD, it, 2);	// both in one go (issue #74)
}

// Well-known talkgroups (Brandmeister and common local numbers)
static const struct { uint32_t id; const char *name; } tgs[] = {
	{ 91, "Worldwide" }, { 93, "N. America" }, { 3100, "USA" }, { 92, "Europe" }, { 95, "Asia-Pacific" },
	{ 8, "Regional" }, { 9, "Local" }, { 2, "Cluster" }, { 310, "TAC 310" }, { 311, "TAC 311" },
	{ 3181, "New England" }, { 9990, "Parrot" }, { 9998, "Echo" }, { 31000, "USA bridge" },
};
#define NTGS ((int)(sizeof tgs / sizeof tgs[0]))
// The country of a DMR ID, from its first three digits (7-digit IDs; the radio ID plan follows the phone country
// codes): shown with the caller when there is no name. A short list of the ones heard most
// A DMR caller as text: callsign and name from the ID database when loaded, else the ID and country; then how far
// and which way, when their position has been heard (GPS Info / LRRP) and ours is known
static uint32_t miles10(int32_t la, int32_t lo);
static const char *dmr_country(uint32_t id);
static int iddb_has(uint32_t id) { char c[8], n[16]; return iddb_count() && iddb_find(id, c, n); }
static char *put_caller(char *p, uint32_t id, int with_where)
{
	char call[8], name[16];
	if (iddb_find(id, call, name)) { p = put_s(p, call); if (name[0]) { p = put_s(p, " "); p = put_s(p, name); } }
	else { p = put_u(p, id, 1, ' '); const char *cn = dmr_country(id); if (cn) { p = put_s(p, "  "); p = put_s(p, cn); } }
	const dmr_pos_t *ps = with_where ? dmr_pos_of(id) : 0;
	if (ps && gps.fix) {
		uint32_t m = miles10(ps->lat_e5, ps->lon_e5);
		p = put_s(p, "  "); p = put_u(p, m / 10, 1, ' ');
		if (m < 100) { *p++ = '.'; p = put_u(p, m % 10, 1, '0'); }
		p = put_s(p, "mi ");
		int64_t dy = ps->lat_e5 - gps.lat_e5, dx = (int64_t)(ps->lon_e5 - gps.lon_e5) * 67 / 100;
		int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
		const char *d = ax * 1000 < ay * 414 ? (dy >= 0 ? "N" : "S") : ay * 1000 < ax * 414 ? (dx >= 0 ? "E" : "W") :
				dy >= 0 ? (dx >= 0 ? "NE" : "NW") : (dx >= 0 ? "SE" : "SW");
		p = put_s(p, d);
	}
	*p = 0;
	return p;
}
static const char *dmr_country(uint32_t id)
{
	if (id < 1000000 || id > 9999999) return 0;
	int p = (int)(id / 10000);
	static const struct { uint16_t lo, hi; const char *n; } c[] = {
		{310,319,"USA"},{302,302,"Canada"},{334,334,"Mexico"},{234,235,"UK"},{262,265,"Germany"},{208,208,"France"},
		{214,214,"Spain"},{222,222,"Italy"},{204,204,"Netherlands"},{206,206,"Belgium"},{228,228,"Switzerland"},
		{232,232,"Austria"},{240,240,"Sweden"},{242,242,"Norway"},{238,238,"Denmark"},{244,244,"Finland"},
		{260,260,"Poland"},{268,268,"Portugal"},{272,272,"Ireland"},{505,505,"Australia"},{530,530,"New Zealand"},
		{440,441,"Japan"},{450,450,"Korea"},{460,460,"China"},{466,466,"Taiwan"},{454,454,"Hong Kong"},
		{724,724,"Brazil"},{722,722,"Argentina"},{730,730,"Chile"},{732,732,"Colombia"},{655,655,"S. Africa"},
		{250,250,"Russia"},{255,255,"Ukraine"},{226,226,"Romania"},{216,216,"Hungary"},{230,230,"Czechia"},
		{202,202,"Greece"},{286,286,"Turkey"},{425,425,"Israel"},{404,406,"India"},{525,525,"Singapore"},
		{502,502,"Malaysia"},{515,515,"Philippines"},{520,520,"Thailand"},{510,510,"Indonesia"} };
	for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) if (p >= c[i].lo && p <= c[i].hi) return c[i].n;
	return 0;
}
static const char *tg_name(uint32_t id)		// 1.3: your own name for it first (chans.h), then the built-in ones
{
	const char *own = chans_tg_name(TGN_DMR, id);
	if (own) return own;
	for (int i = 0; i < NTGS; i++) if (tgs[i].id == id) return tgs[i].name;
	return 0;
}
static char *put_tg(char *p, int kind, uint32_t tg)	// "1234  Name" (the name if it has one)
{
	p = put_u(p, tg, 1, ' ');
	const char *nm = kind == TGN_DMR ? tg_name(tg) : chans_tg_name(kind, tg);
	if (nm) { p = put_s(p, "  "); p = put_s(p, nm); }
	return p;
}

// text that must stay inside a card: a smaller font first (medium -> small), then cut with ".." at the right edge
// the same as an item for gfx_text_panel (issue #74): buf holds the text (64 bytes)
static void fit_item(gfx_item_t *it, char *buf, const font_t *f, int x, int y, const char *s, color_t fg, int right)
{
	if (f == &f_med && x + gfx_text_w(f, s) > right) { f = &f_small; y += 3; }
	int n = (int)strlen(s); if (n > 60) n = 60;
	memcpy(buf, s, (size_t)n); buf[n] = 0;
	if (x + gfx_text_w(f, buf) > right) {
		while (n > 0 && x + gfx_text_w(f, buf) + gfx_text_w(f, "..") > right) buf[--n] = 0;
		while (n > 0 && buf[n - 1] == ' ') buf[--n] = 0;
		buf[n] = '.'; buf[n + 1] = '.'; buf[n + 2] = 0;
	}
	*it = (gfx_item_t){ f, (int16_t)x, (int16_t)y, fg, buf };
}
static int text_fit(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg, int right)
{
	char t[64];
	if (f == &f_med && x + gfx_text_w(f, s) > right) { f = &f_small; y += 3; }
	int n = (int)strlen(s); if (n > 60) n = 60;
	memcpy(t, s, (size_t)n); t[n] = 0;
	if (x + gfx_text_w(f, t) > right) {
		while (n > 0 && x + gfx_text_w(f, t) + gfx_text_w(f, "..") > right) t[--n] = 0;
		while (n > 0 && t[n - 1] == ' ') t[--n] = 0;
		t[n] = '.'; t[n + 1] = '.'; t[n + 2] = 0;
	}
	return gfx_text(f, x, y, t, fg, bg);
}

static void home_side_b(void)
{
	char t[80], *p;
	if (home_full) gfx_round(CARD_X, B_Y, CARD_W, 66, 14, C_CARD, C_BG);
	gfx_item_t it[3]; char bf[3][64]; int ni = 0;	// issue #74: the three lines are drawn in one go at the end
#define SB_FIT(f_, x_, y_, s_, c_) do { if (ni < 3) { fit_item(&it[ni], bf[ni], f_, x_, y_, s_, c_, 206); ni++; } } while (0)
	if (rv.mode == 2) {				// P25: the call from the link control (the vocoder is built in)
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, rv.rx ? "P25 CALL   NAC " : "P25   NAC ");
		for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25.nac >> i) & 15];
		*p = 0;
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM);
		if (!p25.lc_ok) put_s(t, rv.rx ? "Voice" : "Listening");
		else if (p25.group) { p = put_s(t, "TG "); put_tg(p, TGN_P25, p25.tg); }
		else { p = put_s(t, "Private "); put_u(p, p25.dst, 1, ' '); }
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT);
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, "Encrypted, algorithm "); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; *p = 0; }
		else if (p25.lc_ok && p25.src) { p = put_s(t, "From "); put_u(p, p25.src, 1, ' '); }
		else put_s(t, "P25 app: calls and details");
		SB_FIT(&f_small, 14, B_Y + 46, t, p25.es_ok && p25.alg != 0x80 ? C_ORANGE : rv.rx ? C_TEXT : C_DIM);
	} else if (rv.mode == 6) {			// YSF: callsigns from the header / DN data channel
		SB_FIT(&f_small, 14, B_Y + 6, rv.rx ? (ysf.dt == 3 ? "YSF CALL  VW" : "YSF CALL  DN") : "YSF", rv.rx ? C_GREEN : C_DIM);
		SB_FIT(&f_med, 14, B_Y + 24, ysf.src[0] ? ysf.src : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT);
		if (ysf.dst[0]) { p = put_s(t, "To "); put_s(p, ysf.dst); } else if (!codec_ready()) put_s(t, "DN needs the voice codec"); else put_s(t, "DN and VW voice");
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (rv.mode == 7) {			// M17: callsigns from the LSF (by the LICH)
		p = put_s(t, rv.rx ? "M17 CALL   CAN " : "M17   CAN "); put_u(p, m17.can, 1, ' ');
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM);
		SB_FIT(&f_med, 14, B_Y + 24, m17.src[0] ? m17.src : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT);
		if (m17.dst[0]) { p = put_s(t, "To "); put_s(p, m17.dst); } else { p = put_s(t, "Codec 2, my call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (rv.mode == 8) {			// D-STAR: MY / UR from the slow data, the text message
		SB_FIT(&f_small, 14, B_Y + 6, rv.rx ? "D-STAR CALL" : "D-STAR", rv.rx ? C_GREEN : C_DIM);
		SB_FIT(&f_med, 14, B_Y + 24, dstar.my[0] ? dstar.my : rv.rx ? "Voice" : "Listening", rv.rx ? C_CYAN : C_TEXT);
		if (dstar.text[0]) put_s(t, dstar.text); else if (dstar.ur[0]) { p = put_s(t, "UR "); put_s(p, dstar.ur); } else { p = put_s(t, "My call "); put_s(p, saved.call[0] ? saved.call : "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (rv.mode == 5) {			// dPMR (receive only): the caller's ID from the header
		SB_FIT(&f_small, 14, B_Y + 6, rv.rx ? "dPMR CALL" : "dPMR", rv.rx ? C_GREEN : C_DIM);
		if (dpmr.id) { p = put_s(t, "From "); put_u(p, dpmr.id, 1, ' '); } else put_s(t, rv.rx ? "Voice" : "Listening");
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT);
		if (!codec_ready()) put_s(t, "No voice codec installed");	// 1.5 (#83): the called ID too, once both halves are in
		else if (dpmr.to) { p = put_s(t, "To "); p = put_u(p, dpmr.to, 1, ' '); put_s(p, "   receive only"); }
		else put_s(t, "Receive only");
		SB_FIT(&f_small, 14, B_Y + 46, t, C_DIM);
	} else if (rv.mode == 3 || rv.mode == 4) {	// NXDN: the caller from the VCALL
		p = put_s(t, rv.rx ? "NXDN CALL   RAN " : "NXDN   RAN "); put_u(p, nxdn.ran, 1, ' ');
		SB_FIT(&f_small, 14, B_Y + 6, t, rv.rx ? C_GREEN : C_DIM);
		if (nxdn.ids) { p = put_s(t, nxdn.group ? "TG " : "To "); if (nxdn.group) put_tg(p, TGN_NXDN, nxdn.dst); else put_u(p, nxdn.dst, 1, ' '); }
		else put_s(t, rv.rx ? "Voice" : "Listening");
		SB_FIT(&f_med, 14, B_Y + 24, t, rv.rx ? C_CYAN : C_TEXT);
		if (nxdn.ids) { p = put_s(t, "From "); put_u(p, nxdn.src, 1, ' '); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { p = put_s(t, "My NXDN ID "); put_u(p, saved.nxdn_id ? saved.nxdn_id : 1, 1, ' '); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx ? C_TEXT : C_DIM);
	} else if (rv.mode == 1) {
		if (t3.state != T3_OFF && !rv.rx) {
			char tt[80], *q = put_s(tt, t3.state == T3_FOLLOW ? "TIER III  CALL" : t3.state == T3_CAMPED ? "TIER III  CONTROL" : "TIER III  SEARCHING");
			if (t3.unmapped_n) { q = put_s(q, "  ch "); put_u(q, t3.unmapped, 1, ' '); q = put_s(q + strlen(q), "?"); }
			SB_FIT(&f_small, 14, B_Y + 6, tt, C_ORANGE);
		} else
		{ int cs = rv.rx ? crypt_rx_state() : 0;
		  SB_FIT(&f_small, 14, B_Y + 6, cs == 2 ? "ENCRYPTED  (no key)" : cs == 1 ? "IN CALL  (decrypting)" : rv.rx ? "IN CALL" : crypt_tx_on() ? "TALKGROUP  (TX encrypted)" : radio_roam_kept() ? "TALKGROUP  (roaming)" : "TALKGROUP",
			   cs == 2 ? C_RED : rv.rx ? C_GREEN : C_DIM); }
		p = put_s(t, rv.group || !rv.rx ? "TG " : "Private "); p = put_u(p, rv.tg, 1, ' ');
		const char *nm = tg_name(rv.tg);
		if (nm) { p = put_s(p, "  "); put_s(p, nm); }
		SB_FIT(&f_med, 14, B_Y + 24, t, C_CYAN);
		if (rv.rx && dmr_call.emergency) { p = put_s(t, "EMERGENCY  "); put_u(p, rv.src, 1, ' '); }
		else if (rv.rx && dmr_call.alias[0] && !iddb_has(rv.src)) { p = put_s(t, dmr_call.alias); const dmr_pos_t *ps = dmr_pos_of(rv.src); if (ps) { char w[80]; char *q = put_caller(w, rv.src, 1); (void)q; char *d = w; while (*d && !(d[0] == ' ' && d[1] == ' ' && d[2] >= '0' && d[2] <= '9')) d++; if (*d) put_s(p, d); } }
		else if (rv.rx && rv.src) { p = put_s(t, "From "); put_caller(p, rv.src, 1); }
		else if (!codec_ready()) put_s(t, "No voice codec installed");
		else { p = put_s(t, "My ID "); if (radio_dmr_id()) put_u(p, radio_dmr_id(), 1, ' '); else put_s(p, "not set"); }
		SB_FIT(&f_small, 14, B_Y + 46, t, rv.rx && dmr_call.emergency ? C_RED : rv.rx ? C_TEXT : C_DIM);
	} else {
		{ const char *sd = side_b_now() ? "SIDE A" : "SIDE B";
		  char lb[80], *q = put_s(lb, sd); if (rv.dual) put_s(q, "  (dual watch on)"); else put_s(q, "  (* swaps)");
		  SB_FIT(&f_small, 14, B_Y + 6, lb, rv.dual ? C_TEAL : C_DIM); }
		p = put_freq(t, rv.b_hz, 3); p = put_s(p, "  "); put_s(p, rv.b_name);
		SB_FIT(&f_med, 14, B_Y + 24, t, C_TEXT);
		SB_FIT(&f_small, 14, B_Y + 46, mode_name(rv.b_mode), C_DIM);
	}
	gfx_text_panel(13, B_Y + 5, 194, 60, C_CARD, it, ni);
#undef SB_FIT
}

static void home_gps(void)		// the small card at the bottom: GPS and battery
{
	char t[80], b[24], *p = b;
	if (home_full) gfx_round(CARD_X, G_Y, CARD_W, 32, 12, C_CARD, C_BG);
	gfx_icon(14, G_Y + 6, icons_small[IC_GPS], ICON_SMALL, gps.fix ? C_GREEN : C_DIM, C_CARD);
	// the battery on the right first; the GPS words get the room that is left (shorter words if they don't fit)
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V  "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	int room = 206 - gfx_text_w(&f_small, b) - 10 - 40;
	p = t;
	if (!ui_gps_on()) put_s(p, "GPS off");
	else if (gps.fix) { p = put_u(p, gps.used, 1, ' '); put_s(p, " sats, fix"); if (gfx_text_w(&f_small, t) > room) { p = put_u(t, gps.used, 1, ' '); put_s(p, " sats"); } }
	else if (gps.sentences) { p = put_s(t, "No fix, "); p = put_u(p, gps.in_view, 1, ' '); put_s(p, " sats"); if (gfx_text_w(&f_small, t) > room) put_s(t, "No fix"); }
	else { put_s(p, "GPS starting"); if (gfx_text_w(&f_small, t) > room) put_s(t, "GPS..."); }
	gfx_item_t it[2] = { { &f_small, 40, G_Y + 7, gps.fix ? C_TEXT : C_DIM, t }, { &f_small, (int16_t)(206 - gfx_text_w(&f_small, b)), G_Y + 7, !rv.battery_mv || rv.battery > 20 ? C_DIM : C_RED, b } };
	gfx_text_panel(36, G_Y + 7, 171, 19, C_CARD, it, 2);	// in one go: the card is not cleared each second (issue #74)
}

static void home_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round2(CARD_X, HOME_Y, CARD_W, CARD_H, 16, C_CARD, C_BG, C_BG);
	home_full = 1;
	home_name(); home_freq(); home_pills(); home_meter(); home_info();
	home_side_b();
	home_gps();
	home_full = 0;
}

// ---- apps: pages of 3 x 3 tiles and a dock of four ----
typedef struct { const char *name; uint8_t icon; color_t color; uint8_t id; } app_t;
static const app_t apps[] = {
	{ "P25", IC_P25, C_PURPLE, A_P25 }, { "SCOPE", IC_SCOPE, C_GREEN, A_SCOPE }, { "SCAN", IC_SCAN, C_RED, A_SCAN },
	{ "CONTACTS", IC_CONTACTS, C_BLUE, A_CONTACTS }, { "ZONES", IC_ZONES, C_TEAL, A_ZONES },
	{ "CHANNELS", IC_CHANNELS, C_GREEN, A_CHANNELS }, { "RECENT", IC_RECENT, C_ORANGE, A_RECENT },
	{ "APRS", IC_APRS, C_GREEN, A_APRS }, { "SAT", IC_SAT, C_ORANGE, A_SAT },
	{ "WEATHER", IC_WEATHER, C_CYAN, A_WEATHER }, { "REPEAT", IC_REPEAT, C_TEAL, A_REPEAT }, { "FM", IC_FM, C_PINK, A_FM },
	{ "PAGER", IC_PAGER, C_PURPLE, A_PAGER }, { "DUAL", IC_DUAL, C_ORANGE, A_DUAL }, { "CLOCK", IC_RECENT, C_BLUE, A_CLOCK },
	{ "SIGNALS", IC_PAGER, C_ORANGE, A_SIGNALS }, { "HUNT", IC_SCAN, C_RED, A_HUNT }, { "GAMES", IC_GAME, C_GREEN, A_GAME }, { "TOOLS", IC_TOOLS, C_GRAY, A_TOOLS }, { "GPS", IC_GPS, C_BLUE, A_GPS }, { "CB", IC_RADIO, C_ORANGE, A_CB },
	{ "SSTV", IC_IMAGE, C_TEAL, A_SSTV },	// last, so the website's hide mask keeps its bits
};
static const app_t dock[] = {
	{ "CALL", IC_PHONE, C_GREEN, A_CALL }, { "TEXT", IC_CHAT, C_PURPLE, A_TEXT }, { "RADIO", IC_RADIO, C_BLUE, A_NONE },
	{ "SETUP", IC_SETTINGS, C_GRAY, A_NONE },
};
#define NAPPS ((int)(sizeof apps / sizeof apps[0]))
// The website's builder can leave apps off the app screen: it finds "WXAPPS" in the image and sets the mask after it
// (bit i hides apps[i]). Hidden apps still work from their keys; they are only left off the grid.
static const volatile struct { char magic[8]; uint32_t hide; } appmask = { "WXAPPS", 0 };
static uint8_t vis[NAPPS]; static int nvis = -1;
static void vis_init(void) { nvis = 0; for (int i = 0; i < NAPPS; i++) if (!(appmask.hide >> i & 1)) vis[nvis++] = (uint8_t)i; if (!nvis) { for (int i = 0; i < NAPPS; i++) vis[i] = (uint8_t)i; nvis = NAPPS; } }
#define NV (nvis < 0 ? (vis_init(), nvis) : nvis)
#define APP(i) apps[vis[i]]
#define PAGE 9
#define NPAGES ((NV + PAGE - 1) / PAGE)

static void tile(int i)
{
	int sel = i == app_i;
	if (i >= NV) {
		// Eric (#93): the tiles 5 px in from the dock's sides, as at the top and bottom; the selected one keeps its
		// colour and white icon, with a ring round it in the theme's ring colour (C_RING: yellow on Outdoor)
		int k = i - NV, cx = 30 + k * 160 / 3, y = 266;
		color_t c = dock[k].color;
		gfx_round_ring(cx - 19, y - 1, 38, 38, 10, sel ? 3 : 1, sel ? C_RING : C_GROUP, c, C_GROUP);
		gfx_icon(cx - 10, y + 8, icons_small[dock[k].icon], ICON_SMALL, C_WHITE, c);
		return;
	}
	int page = i / PAGE, k = i - page * PAGE;
	int cx = 37 + (k % 3) * 73, y = 27 + (k / 3) * 73;	// rows 73 apart: the page dots get their own line
	color_t under = C_BG, c = APP(i).color;
	gfx_round_ring(cx - 27, y - 1, 54, 54, 14, sel ? 3 : 1, sel ? C_RING : under, c, under);	// Eric (#93), each pixel once
	gfx_icon(cx - 15, y + 11, icons[APP(i).icon], ICON_SIZE, C_WHITE, c);
	gfx_text_c(&f_tiny, cx, y + 54, APP(i).name, sel ? C_TEXT : C_DIM, under);	// (the page is cleared first: no fill under it)
}

static void dock_draw(void)
{
	gfx_round(7, 261, 206, 46, 14, C_GROUP, C_BG);	// tile radius 9 + the 5px gap
	for (int k = 0; k < 4; k++) tile(NV + k);
}

static void apps_draw(void)
{
	int page = app_i < NV ? app_i / PAGE : (page_last < 0 ? 0 : page_last);
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	for (int i = page * PAGE; i < NV && i < page * PAGE + PAGE; i++) tile(i);
	for (int p = 0; p < NPAGES; p++)
		gfx_round(SAFE_W / 2 - NPAGES * 6 + p * 12 + 3, 250, 6, 6, 3, p == page ? C_TEXT : C_SEP, C_BG);
	dock_draw();
}

static void open_app(int id);
static void settings_draw(void);
static void call_open(void);

// The web demo's "try this" buttons: open an app by its place in the list (dock: NAPPS + 0..3), -1 home
#ifdef WASM
void ui_demo_setting(int i, int v)	// the website's Studio preview: a Settings row, applied as on the radio
{
	if (i < 0 || i >= NSET) return;
	settings[i].v = (uint8_t)v; settings_apply(i); theme_redraw = 0; ui_redraw();
}
#endif
void ui_demo_theme(int v) { settings[SET_THEME].v = (uint8_t)v; *slot(SET_THEME) = (uint8_t)v; settings_apply(SET_THEME); theme_redraw = 0; ui_redraw(); }	// pictures: a theme
void ui_demo_tz(int v) { settings[SET_TZ].v = (uint8_t)v; *slot(SET_TZ) = (uint8_t)v; }	// the web demo: New York time
static void about_draw(void);
void ui_demo_open(int i)
{
	if (i == 999) { screen = S_ABOUT; about_draw(); return; }	// tests: the About screen (EA7JRS)
	if (i >= 200 && i < 200 + A_NONE) { open_app(i - 200); return; }	// any app by its number (tests)
	if (i >= 100) {			// a tool: 100 graph, 101 tone scan, 102 Morse, 103 S-meter, 104 waypoints, 105 DTMF, 106 WIRES-X, 107 network, 108 reference, 109 radio check, 110 DMR check
		static const uint8_t t[] = { A_RSSI, A_TONE, A_MORSE, A_SMETER, A_WAYPT, A_DTMF, A_WIRESX, A_NET, A_REF, A_RADIOCHK, A_DMRCHK };
		if (i - 100 < (int)sizeof t) open_app(t[i - 100]);
		return;
	}
	if (i < 0 || i == NAPPS + 2) { screen = S_HOME; home_draw(); return; }
	if (i >= NAPPS + 4) return;
	app_i = i;
	if (i == NAPPS + 3) { screen = S_SETTINGS; set_grp = set_par = -1; set_i = set_top = 0; settings_draw(); }
	else open_app(i < NAPPS ? apps[i].id : dock[i - NAPPS].id);
}
static void apps_key(int k)
{
	int old = app_i, page = app_i < NV ? app_i / PAGE : (page_last < 0 ? 0 : page_last);
	if (k == K_BACK) { screen = S_HOME; home_draw(); return; }
	if (k == K_OK) {
		if (app_i == NV + 3) { screen = S_SETTINGS; set_grp = set_par = -1; set_i = set_top = 0; settings_draw(); }
		else if (app_i == NV + 2) { screen = S_HOME; home_draw(); }	// RADIO: back home
		else open_app(app_i < NV ? APP(app_i).id : dock[app_i - NV].id);
		return;
	}
	if (k >= K_1 && k <= K_9) {
		int i = page * PAGE + (k - K_1);
		if (i < NV) { app_i = i; open_app(APP(i).id); return; }
	} else if (k == K_0) app_i = page + 1 >= NPAGES ? 0 : (page + 1) * PAGE;
	// UV-32 moves: P1 / P2 left and right through the tiles and the dock; Up / Down a row (the top row's Up and the
	// dock's Down turn the page)
	else if (k == K_P2) app_i = (app_i + 1) % (NV + 4);
	else if (k == K_P1) app_i = (app_i + NV + 3) % (NV + 4);
	else if (k == K_DOWN && app_i < NV) {
		int pg = app_i / PAGE, col = (app_i - pg * PAGE) % 3;
		app_i = app_i + 3 < NV && (app_i + 3) / PAGE == pg ? app_i + 3 : NV + (col > 3 ? 3 : col);
	} else if (k == K_DOWN) app_i = page + 1 >= NPAGES ? 0 : (page + 1) * PAGE;
	else if (k == K_UP && app_i >= NV) {
		int pg = page, c = app_i - NV > 2 ? 2 : app_i - NV, t = pg * PAGE + 6 + c;
		while (t >= NV && t >= pg * PAGE + 3) t -= 3;
		if (t < NV) app_i = t;
	} else if (k == K_UP) {
		int pg = app_i / PAGE;
		if (app_i - pg * PAGE >= 3) app_i -= 3;
		else app_i = pg ? (pg - 1) * PAGE : ((NV - 1) / PAGE) * PAGE;
	}
	int npage = app_i < NV ? app_i / PAGE : page;
	if (app_i < NV) page_last = npage;
	if (npage != page && app_i < NV) { apps_draw(); return; }
	if (old != app_i) { tile(old); tile(app_i); }	// (#93: a tile is drawn whole, its ring or none, so the dock stays)
}

// ---- an app's page: the status bar, a title, a body ----
static void app_title(const char *t)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_text_c(&f_big, SAFE_W / 2, 19, t, C_TEXT, C_BG);
}

// ---- P25: a live monitor of the receiver (conventional, Phase 1) ----
#define P25_LOG 3
static struct { uint16_t tg; uint32_t src; uint8_t group, enc, h, m; } p25_log[P25_LOG];
static int p25_nlog;
static void p25_track(void)		// once a second: a new call (or a new talker) goes to the top of the log
{
	static uint8_t was;
	static uint32_t seen_lc;
	if (!p25.active) { was = 0; return; }
	if (p25.lc_ok == seen_lc && was) return;
	int is_new = !was || p25_nlog == 0 || p25_log[0].tg != p25.tg || p25_log[0].src != p25.src;
	was = 1;
	if (p25.lc_ok == seen_lc && p25_nlog) return;	// no link control yet for this call: wait for it
	seen_lc = p25.lc_ok;
	if (!is_new) return;
	for (int i = P25_LOG - 1; i > 0; i--) p25_log[i] = p25_log[i - 1];
	p25_log[0].tg = p25.group ? p25.tg : 0; p25_log[0].src = p25.src; p25_log[0].group = p25.group;
	p25_log[0].enc = p25.es_ok && p25.alg != 0x80; p25_log[0].h = time_known ? rv.hour : 99; p25_log[0].m = rv.minute;
	if (p25_nlog < P25_LOG) p25_nlog++;
}
static uint32_t p25_tg_edit; static int p25_editing;	// typing a talk group: * starts, OK sets
static void p25_save_tx(void)
{
	saved.v[20] = (uint8_t)(radio_p25_nac() >> 8); saved.v[21] = (uint8_t)radio_p25_nac();
	saved.v[22] = (uint8_t)(radio_p25_tg() >> 8); saved.v[23] = (uint8_t)radio_p25_tg();
	if (saved.v[0] == 0xFF) for (int i = 0; i < NSET; i++) if (settings[i].n) *slot(i) = settings[i].v;	// (first save: the rows too)
	settings_dirty();
}
static void p25_draw(int full)
{
	char t[96], *p;	// 1.1.2: room for the diagnostic line (40 overflowed while sending and crashed the radio)
	static const char hx[] = "0123456789ABCDEF";
	int on = rv.mode == 2;
	if (full) {
		app_title("P25");
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, on ? "*TG  #NAC  0 trunk  1 filter  2/3 sys" : "OK: listen to P25 here", C_DIM, C_BG);
		if (on) gfx_text_c(&f_tiny, SAFE_W / 2, 293, "Trunk call: 4 skip this TG  5 hold it", C_DIM, C_BG);
	}
	// issue #74: each part is drawn in one go (gfx_text_panel), the cards only on a full drawing: this runs each second
	gfx_item_t it[6]; char bf[6][96]; int ni;
#define P_ADD(f_, x_, y_, s_, c_) do { strncpy(bf[ni], s_, 95); bf[ni][95] = 0; it[ni] = (gfx_item_t){ f_, (int16_t)(x_), (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
#define P_ADDC(f_, y_, s_, c_) P_ADD(f_, SAFE_W / 2 - gfx_text_w(f_, s_) / 2, y_, s_, c_)
	// what PTT sends
	ni = 0;
	p = put_s(t, radio_p25_tx() ? "SENDING  NAC " : "TX  NAC ");
	for (int i = 8; i >= 0; i -= 4) *p++ = hx[(radio_p25_nac() >> i) & 15];
	p = put_s(p, "  TG ");
	if (p25_editing) { p = put_u(p, p25_tg_edit, 1, ' '); *p++ = '_'; *p = 0; }
	else p = put_u(p, radio_p25_tg(), 1, ' ');
	p = put_s(p, "  ID ");
	if (saved.dmr_id) put_u(p, saved.dmr_id, 1, ' '); else put_s(p, "not set");
	P_ADDC(&f_tiny, 262, t, radio_p25_tx() ? C_RED : p25_editing ? C_ORANGE : C_TEXT);
	gfx_text_panel(0, 260, SAFE_W, 16, C_BG, it, ni);
	if (full) gfx_round(CARD_X, 46, CARD_W, 92, 14, C_CARD, C_BG);
	ni = 0;
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	P_ADD(&f_med, 14, 52, t, C_TEXT);
	uint32_t thz; uint16_t ttg;
	int tvoice = radio_trunk_voice(&thz, &ttg);
	if (!on) { p = put_s(t, "Off: the radio is on "); put_s(p, mode_name(rv.mode)); }
	else if (radio_trunking()) {
		if (tvoice) { p = put_s(t, rv.rx ? "TRUNK CALL  " : "TRUNK  "); p = put_freq(p, thz, 4); }
		else if (radio_trunk_cc_lost()) put_s(t, "Control ch. lost: trying");
		else if (p25t.seen) { p = put_s(t, "Control ch.  sys "); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25t.sysid >> i) & 15];
			p = put_s(p, " site "); put_u(p, p25t.site, 1, ' '); }
		else put_s(t, "Trunk: finding control ch.");
	}
	else if (rv.rx) put_s(t, "IN CALL");
	else put_s(t, "Listening");
	P_ADD(&f_small, 14, 76, t, !on ? C_DIM : rv.rx ? C_GREEN : radio_trunking() ? C_PURPLE : C_TEXT);
	if (on) {
		p = put_s(t, "NAC "); for (int i = 8; i >= 0; i -= 4) *p++ = hx[(p25.nac >> i) & 15];
		p = put_s(p, "   ");
		if (p25.lc_ok) { if (p25.group) { p = put_s(p, "TG "); p = put_tg(p, TGN_P25, p25.tg); } else { p = put_s(p, "to "); p = put_u(p, p25.dst, 1, ' '); } }
		*p = 0;
		fit_item(&it[ni], bf[ni], &f_small, 14, 96, t, C_CYAN, 200); ni++;
		if (p25.es_ok && p25.alg != 0x80) { p = put_s(t, "Encrypted (alg "); *p++ = hx[p25.alg >> 4]; *p++ = hx[p25.alg & 15]; put_s(p, ")"); }
		else if (p25.lc_ok && p25.src) { p = put_s(t, "From "); put_u(p, p25.src, 1, ' '); }
		else put_s(t, p25.ldus ? "Clear voice" : "No P25 heard yet");
		P_ADD(&f_small, 14, 116, t, p25.es_ok && p25.alg != 0x80 ? C_ORANGE : C_TEXT);
	}
	gfx_text_panel(12, 50, 198, 85, C_CARD, it, ni);
	// the log
	if (full) gfx_round(CARD_X, 144, CARD_W, 86, 14, C_CARD, C_BG);
	ni = 0;
	P_ADD(&f_tiny, 14, 148, "RECENT CALLS", C_DIM);
	if (!p25_nlog) P_ADD(&f_small, 14, 168, "None yet", C_DIM);
	for (int i = 0; i < p25_nlog && ni < 6; i++) {
		p = t;
		if (p25_log[i].h < 24) { p = put_u(p, p25_log[i].h, 2, '0'); *p++ = ':'; p = put_u(p, p25_log[i].m, 2, '0'); *p++ = ' '; }
		const char *lnm = p25_log[i].group ? chans_tg_name(TGN_P25, p25_log[i].tg) : 0;
		if (lnm) p = put_s(p, lnm);			// 1.3: its name in place of the number and the caller
		else if (p25_log[i].group) { p = put_s(p, "TG "); p = put_u(p, p25_log[i].tg, 1, ' '); } else p = put_s(p, "Private");
		if (!lnm && p25_log[i].src) { p = put_s(p, "  "); p = put_u(p, p25_log[i].src, 1, ' '); }
		if (p25_log[i].enc) p = put_s(p, "  enc");
		*p = 0;
		P_ADD(&f_small, 14, 166 + i * 20, t, i ? C_DIM : C_TEXT);
	}
	gfx_text_panel(12, 146, 197, 79, C_CARD, it, ni);
	// the receiver's numbers
	ni = 0;
	if (on) {
		if (radio_trunking()) {
			if (p25t.oob && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, "Calls on "); p = put_freq(p, p25t.oob_hz, 3); put_s(p, ": out of range"); }
			else if (p25t.phase2 && (p25t.grants <= p25t.oob + p25t.phase2 + p25t.enc)) { p = put_s(t, "Phase 2: can't follow TG "); put_u(p, p25t.phase2_tg, 1, ' '); }
			else {
				p = put_s(t, "Blocks "); p = put_u(p, p25t.tsbks, 1, ' '); p = put_s(p, "  calls "); p = put_u(p, p25t.grants, 1, ' ');
				if (p25t.enc) { p = put_s(p, "  enc "); p = put_u(p, p25t.enc, 1, ' '); }
				if (radio_trunk_lockouts()) { p = put_s(p, "  skip "); p = put_u(p, (uint32_t)radio_trunk_lockouts(), 1, ' '); }
				if (radio_trunk_system()) { p = put_s(p, "  sys "); p = put_u(p, (uint32_t)radio_trunk_system(), 1, ' '); }
				p = put_s(p, radio_trunk_filter_tg() ? "  TG only" : "");
			}
		} else {
		p = put_s(t, "Frames "); p = put_u(p, p25.ldus, 1, ' '); p = put_s(p, "  errors "); p = put_u(p, p25.bad, 1, ' ');
		p = put_s(p, "  LC "); p = put_u(p, p25.lc_ok, 1, ' '); p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%");
		}
		P_ADDC(&f_tiny, 240, t, radio_trunking() && p25t.phase2 ? C_ORANGE : C_DIM);
	}
	gfx_text_panel(0, 236, SAFE_W, 20, C_BG, it, ni);
#undef P_ADD
#undef P_ADDC
}
// ---- signals: what the FM decoders heard (Settings > Decoders) ----
static void signals_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Signals");
		gfx_text_c(&f_tiny, SAFE_W / 2, 280, settings[SET_DECODE].v ? "*: clear   decoding on FM" : "Turn on Settings > Decoders", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 52, CARD_W, 64, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 56, "DTMF", C_DIM, C_CARD);
	gfx_text(&f_med, 14, 72, an_heard.dtmf[0] ? an_heard.dtmf : "-", C_TEXT, C_CARD);
	gfx_round(CARD_X, 122, CARD_W, 64, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 126, "MDC-1200", C_DIM, C_CARD);
	if (an_heard.mdc_count) {
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, "ID ");
		for (int i = 12; i >= 0; i -= 4) *p++ = hx[(an_heard.mdc_unit >> i) & 15];
		p = put_s(p, an_heard.mdc_op == 0x01 ? (an_heard.mdc_arg & 0x80 ? "  PTT start" : "  PTT end") : "  other");
		*p = 0;
	} else put_s(t, "-");
	gfx_text(&f_med, 14, 142, t, C_CYAN, C_CARD);
	gfx_round(CARD_X, 192, CARD_W, 80, 14, C_CARD, C_BG);
	p = put_s(t, "MORSE");
	if (an_heard.cw_wpm) { p = put_s(p, "  "); p = put_u(p, an_heard.cw_wpm, 1, ' '); put_s(p, " WPM"); }
	gfx_text(&f_tiny, 14, 196, t, C_DIM, C_CARD);
	const char *cw = an_heard.cw;
	int len = (int)strlen(cw);
	char l1[20] = { 0 }, l2[20] = { 0 };		// the last 36 characters on two lines
	const char *s = len > 36 ? cw + len - 36 : cw;
	int sl = (int)strlen(s);
	memcpy(l1, s, (size_t)(sl > 18 ? 18 : sl));
	if (sl > 18) memcpy(l2, s + 18, (size_t)(sl - 18));
	gfx_text(&f_small, 14, 214, l1[0] ? l1 : "-", C_TEXT, C_CARD);
	gfx_text(&f_small, 14, 238, l2, C_TEXT, C_CARD);
}

// ---- hunt: find a nearby transmitter (a sweep of VHF and UHF, then a fine one round the strongest), or fox-hunt
// on the current frequency (the signal big, with its peak) ----
static int hunt_mode;			// 0 find, 1 fox
static int hunt_win, hunt_fine, hunt_seen;
static uint32_t hunt_best_hz, hunt_found_hz;
static int16_t hunt_best, hunt_found = -200, fox_peak = -200;
#define HUNT_STEP 100000u		// coarse: 41 points 100 kHz apart = 4.1 MHz a window, the whole of 136-174 + 400-480 in about 12 s
#define HUNT_WIN (41u * HUNT_STEP)
#define HUNT_VHF ((38000000u + HUNT_WIN - 1) / HUNT_WIN)	// windows over 136-174
#define HUNT_WINS (HUNT_VHF + (80000000u + HUNT_WIN - 1) / HUNT_WIN)	// and 400-480 MHz
static uint32_t hunt_center(int w)
{
	if (w < (int)HUNT_VHF) return 136000000u + HUNT_WIN / 2 + (uint32_t)w * HUNT_WIN;
	return 400000000u + HUNT_WIN / 2 + (uint32_t)(w - (int)HUNT_VHF) * HUNT_WIN;
}
static void hunt_start(void) { hunt_win = 0; hunt_fine = 0; hunt_best = -200; scope_start(hunt_center(0), HUNT_STEP); hunt_seen = scope_pass(); }
// 1.5 (Discord, Eric): what the fine sweeps found, the strongest first: up to six frequencies with the strongest reading
// of each (one within 15 kHz of another is the same signal); 1-6 listens there, * clears the list
static struct { uint32_t hz; int16_t dbm; } hunt_list[6];
static int hunt_n;
static void hunt_note(uint32_t hz, int dbm)
{
	int i = 0;
	while (i < hunt_n && (hz > hunt_list[i].hz ? hz - hunt_list[i].hz : hunt_list[i].hz - hz) > 15000u) i++;
	if (i < hunt_n) { if (dbm > hunt_list[i].dbm) { hunt_list[i].dbm = (int16_t)dbm; hunt_list[i].hz = hz; } }
	else if (hunt_n < 6) { hunt_list[hunt_n].hz = hz; hunt_list[hunt_n].dbm = (int16_t)dbm; hunt_n++; }
	else if (dbm > hunt_list[5].dbm) { hunt_list[5].hz = hz; hunt_list[5].dbm = (int16_t)dbm; }
	for (int a = 1; a < hunt_n; a++)
		for (int b = a; b > 0 && hunt_list[b].dbm > hunt_list[b - 1].dbm; b--) { __typeof__(hunt_list[0]) t = hunt_list[b]; hunt_list[b] = hunt_list[b - 1]; hunt_list[b - 1] = t; }
}
static void hunt_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Hunt");
		gfx_text_c(&f_tiny, SAFE_W / 2, 280, hunt_mode ? "#: find mode   *: reset peak   0: att" : "OK 1-6: listen  *: clear  #: fox  0: att", C_DIM, C_BG);
	}
	// 1.5: the card once; what changes is painted in place, each pixel once (it was cleared each time: issue #74)
	if (full) gfx_round(CARD_X, 52, CARD_W, 210, 14, C_CARD, C_BG);
	if (hunt_mode) {			// fox: the signal on this frequency (redrawn in place 5 times a second)
		int d = rf.dbm;
		if (d > fox_peak) fox_peak = (int16_t)d;
		p = put_freq(t, rv.hz, 4); put_s(p, rf_atten_on() ? " MHz  ATT" : " MHz");	// 1.5: the attenuator (0)
		if (full) gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
		p = put_s(t, d < 0 ? "-" : ""); put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' ');
		int nw = gfx_text_w(&f_freq, t), uw = gfx_text_w(&f_small, " dBm"), x0 = SAFE_W / 2 - (nw + uw) / 2;
		{ gfx_item_t it[2] = { { &f_freq, (int16_t)x0, 90, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, t }, { &f_small, (int16_t)(x0 + nw), 110, C_DIM, " dBm" } };
		  gfx_text_panel(14, 88, 192, 46, C_CARD, it, 2); }
		int w = (d + 130) * 190 / 90; if (w < 0) w = 0; if (w > 190) w = 190;
		int pw = (fox_peak + 130) * 190 / 90; if (pw < 0) pw = 0; if (pw > 190) pw = 190;
		{	// the bar and the peak mark, a row at a time
			color_t row[192], bc = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEAL;
			for (int y = 154; y < 188; y++) {
				for (int x = 0; x < 192; x++) {
					int bx = x - 1;		// (the bar from x 15, the row from x 14)
					color_t c = C_CARD;
					if (y >= 160 && y < 182 && bx >= 0 && bx < 190) c = bx < w ? bc : C_GROUP;
					if (pw > 0 && y >= 156 && y < 186 && bx >= pw - 2 && bx < pw + 1) c = C_RED;
					row[x] = c;
				}
				gfx_row(14, y, row, 192);
			}
		}
		p = put_s(t, "Peak "); p = put_s(p, fox_peak < 0 ? "-" : ""); p = put_u(p, (uint32_t)(fox_peak < 0 ? -fox_peak : fox_peak), 1, ' '); put_s(p, " dBm");
		gfx_text_box(&f_small, 14, 198, 192, 22, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - 14, 2, t, C_TEXT, C_CARD);
		return;
	}
	{ const char *h = hunt_fine ? (rf_atten_on() ? "FINE SWEEP  ATT" : "FINE SWEEP") : (rf_atten_on() ? "SWEEPING VHF + UHF  ATT" : "SWEEPING VHF + UHF"); gfx_text_box(&f_tiny, 14, 56, 192, 16, 0, 2, h, C_DIM, C_CARD); }
	int done = hunt_fine ? (int)HUNT_WINS : hunt_win, dw = done * 190 / (int)HUNT_WINS;
	if (dw > 0) gfx_fill(15, 76, dw, 6, C_CYAN);
	if (dw < 190) gfx_fill(15 + dw, 76, 190 - dw, 6, C_GROUP);
	char t2[80]; gfx_item_t it[2]; int n = 1;
	if (hunt_found > -200) {
		p = put_freq(t, hunt_found_hz, 4); put_s(p, " MHz");
		it[0] = (gfx_item_t){ &f_med, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_med, t) / 2), 110, C_TEXT, t };
		p = put_s(t2, hunt_found < 0 ? "-" : ""); p = put_u(p, (uint32_t)(hunt_found < 0 ? -hunt_found : hunt_found), 1, ' '); put_s(p, " dBm, strongest heard");
		it[1] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t2) / 2), 146, hunt_found > -90 ? C_GREEN : C_DIM, t2 }; n = 2;
	} else if (hunt_best > -100) {		// something well over the noise already
		p = put_s(t, "Strongest so far "); put_freq(p, hunt_best_hz, 3);
		it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t) / 2), 120, C_ORANGE, t };
	} else it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, "Waiting for a nearby radio") / 2), 120, C_DIM, "Waiting for a nearby radio" };
	gfx_text_panel(10, 100, 200, 70, C_CARD, it, n);
	if (hunt_n) {				// 1.5: the list, each box painted once (it covers the two lines below)
		gfx_text_box(&f_tiny, 14, 182, 192, 16, 0, 0, "Found, strongest first", C_DIM, C_CARD);
		for (int i = 0; i < 6; i++) {		// the key's digit dim, then the frequency and the reading
			char n[2] = { (char)('1' + i), 0 }, c[32], *q = c;
			int x = 14 + (i & 1) * 96, y = 198 + (i >> 1) * 16, d = i < hunt_n ? hunt_list[i].dbm : 0;
			q = put_freq(q, i < hunt_n ? hunt_list[i].hz : 0, 3); *q++ = ' ';
			q = put_s(q, d < 0 ? "-" : ""); put_u(q, (uint32_t)(d < 0 ? -d : d), 1, ' ');
			gfx_item_t it[2] = { { &f_tiny, (int16_t)x, (int16_t)y, C_DIM, n }, { &f_tiny, (int16_t)(x + 11), (int16_t)y, C_TEXT, c } };
			gfx_text_panel(x, y, 96, 16, C_CARD, it, i < hunt_n ? 2 : 0);
		}
	} else if (full) {
		gfx_text_c(&f_tiny, SAFE_W / 2, 190, "Key up a radio close by: it shows", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 206, "here as the strongest signal", C_DIM, C_CARD);
	}
}
static void hunt_tick(void)		// a sweep finished: the next window, then the fine sweep round the best
{
	if (scope_pass() == hunt_seen) return;
	hunt_seen = scope_pass();
	int best = 0, sum = 0;
	for (int i = 0; i < SCOPE_N; i++) { sum += scope_dbm[i]; if (scope_dbm[i] > scope_dbm[best]) best = i; }
	int avg = sum / SCOPE_N, peak = scope_dbm[best];
	uint32_t hz = scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step());
	if (hunt_fine) {			// the fine sweep's peak is the answer; then round again
		hunt_found = (int16_t)peak; hunt_found_hz = hz;
		if (peak > -105) hunt_note(hz, peak);	// 1.5: the list (a reading in the noise is not one)
		hunt_start();
	} else {
		// the strongest reading of the whole sweep wins: a radio close by overloads the front end, so it also shows
		// (weaker) all over the band, and the first window that "stands out" was often the wrong one
		(void)avg;
		if (peak > hunt_best) { hunt_best = (int16_t)peak; hunt_best_hz = hz; }
		if (++hunt_win < (int)HUNT_WINS) scope_start(hunt_center(hunt_win), HUNT_STEP);
		else if (hunt_best > -120) { hunt_fine = 1; scope_start(hunt_best_hz, 5000); }	// +-100 kHz round it
		else hunt_start();		// nothing above the noise: round again
		hunt_seen = scope_pass();
	}
	if (screen == S_APP && app_id == A_HUNT) hunt_draw(0);
}

#include "boot.h"
#include "games.inc"

// ---- Text: DMR texts in DMR, WaveX texts (UV-32 / AR-5RM) otherwise; multi-tap typing ----
static char tx_comp[51]; static int tx_clen, tx_tapkey = -1, tx_tapi; static uint32_t tx_tap_ms;
static const char *const taps[10] = { " 0", ".,?!-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
static int text_wrap(const char *s, char out[3][52])	// word wrap into up to 3 lines of a bubble (184 pixels)
{
	int n = 0, len = (int)strlen(s), i = 0;
	while (i < len && n < 3) {
		while (s[i] == ' ') i++;
		int end = i, brk = -1;
		char ln[52];
		while (end < len && end - i < 50) {
			memcpy(ln, s + i, (size_t)(end - i + 1)); ln[end - i + 1] = 0;
			if (gfx_text_w(&f_tiny, ln) > 184) break;
			if (s[end] == ' ') brk = end;
			end++;
		}
		if (end < len && brk > i && n < 2) end = brk;	// break at the last space that fits
		memcpy(out[n], s + i, (size_t)(end - i)); out[n][end - i] = 0;
		n++; i = end;
	}
	return n ? n : (out[0][0] = 0, 1);
}
// An empty screen, iPhone style: the app's tile in a card with a line or two about what will show here
static void empty_card_at(int y, int icon, color_t col, const char *l1, const char *l2, const char *l3)
{
	gfx_round(CARD_X, y, CARD_W, l3 ? 166 : 150, 14, C_CARD, C_BG);
	gfx_round(SAFE_W / 2 - 27, y + 18, 54, 54, 14, col, C_CARD);
	gfx_icon(SAFE_W / 2 - 15, y + 30, icons[icon], ICON_SIZE, C_WHITE, col);
	gfx_text_c(&f_small, SAFE_W / 2, y + 86, l1, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, y + 112, l2, C_DIM, C_CARD);
	if (l3) gfx_text_c(&f_tiny, SAFE_W / 2, y + 128, l3, C_DIM, C_CARD);
}
static void text_draw(int full)
{
	char t[80], *p;
	int dmr = rv.mode == 1;
	if (full) {
		{ char tt[80], *tp = put_freq(tt, rv.hz, 3); put_s(tp, dmr ? " DMR" : " MHz"); app_title(tt); }	// the frequency texts go out on, not just "Text"
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, dmr ? "OK: send to the talk group   *: delete" : "OK send   * # delete   P1 P2 quick texts", C_DIM, C_BG);
	}
	gfx_fill(0, 50, SAFE_W, 200, C_BG);
	if (!dmr && wxt.syncs) {		// what the receiver made of what it heard (for checking with another radio)
		p = put_s(t, "Heard "); p = put_u(p, wxt.syncs, 1, ' '); p = put_s(p, "   good "); p = put_u(p, wxt.good, 1, ' ');
		p = put_s(p, "   bad "); put_u(p, wxt.bad, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 50, t, C_DIM, C_BG);
	}
	int y = 246;
	int n = dmr ? dmr_nmsg : wxt.n;
	if (!n) {
		empty_card_at(60, IC_CHAT, C_GREEN, "No texts yet", dmr ? "Texts to and from this talk group" : "Texts with WaveX UV-32 and",
			      dmr ? "show up here" : "AR-5RM radios on this frequency");
	}
	for (int i = n - 1; i >= 0 && y > 60; i--) {
		const char *s; int mine, st = 0;
		if (dmr) { s = dmr_msgs[i].text; mine = dmr_msgs[i].mine; }
		else { s = wxt.log[i].t; mine = wxt.log[i].st != WX_GOT; st = wxt.log[i].st; }
		char ln[3][52];
		int lines = text_wrap(s, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		if (mine && !dmr) {
			const char *cap = st == WX_OK ? "Delivered" : st == WX_FAIL ? "Not delivered" : "Sending...";
			gfx_text_r(&f_tiny, 214, y - 12, cap, st == WX_FAIL ? C_RED : C_DIM, C_BG);
			y -= 14;
		} else if (!mine) {
			p = put_s(t, "From ");
			if (dmr) put_u(p, dmr_msgs[i].src, 1, ' '); else put_u(p, wxt.log[i].from, 1, ' ');
			gfx_text(&f_tiny, 10, y - 12, t, C_DIM, C_BG);
			y -= 14;
		}
		y -= h;
		if (y < 68) break;
		int x = mine ? 214 - w : 6;
		gfx_round(x, y, w, h, 10, mine ? C_BLUE : C_GROUP, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], mine ? C_WHITE : C_TEXT, mine ? C_BLUE : C_GROUP);
		y -= 6;
	}
	gfx_round(CARD_X, 256, CARD_W, 32, 12, C_CARD, C_BG);
	if (tx_clen) {			// the end of what is typed, as much as fits
		const char *s = tx_comp;
		while (*s && gfx_text_w(&f_small, s) > 190) s++;
		gfx_text(&f_small, 14, 262, s, C_TEXT, C_CARD);
		gfx_fill(14 + gfx_text_w(&f_small, s) + 1, 263, 2, 17, C_BLUE);	// the cursor
	}
	else gfx_text(&f_small, 14, 262, dmr ? "Type a DMR text" : "Type a text", C_DIM, C_CARD);
}
static void text_key(int k)
{
	if (k >= K_0 && k <= K_9) {
		int d = k - K_0;
		const char *set = taps[d];
		int n = (int)strlen(set);
		if (d == tx_tapkey && tx_tap_ms < 1000 && tx_clen) { tx_tapi = (tx_tapi + 1) % n; tx_comp[tx_clen - 1] = set[tx_tapi]; }
		else if (tx_clen < 50) { tx_tapi = 0; tx_comp[tx_clen++] = set[0]; tx_comp[tx_clen] = 0; }
		tx_tapkey = d; tx_tap_ms = 0;
		text_draw(0);
		return;
	}
	tx_tapkey = -1;
	if (k == K_P1 || k == K_P2) {		// quick texts, one after another
		static const char *const quick[] = { "OK", "YES", "NO", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "BE RIGHT BACK", "ALL GOOD", "73" };
		static int qi = -1; int nq = (int)(sizeof quick / sizeof quick[0]);
		qi = k == K_P2 ? (qi + 1) % nq : (qi + nq - 1) % nq;
		strcpy(tx_comp, quick[qi]); tx_clen = (int)strlen(tx_comp);
		text_draw(0); return;
	}
	if ((k == K_STAR || k == K_HASH) && tx_clen) { tx_comp[--tx_clen] = 0; text_draw(0); return; }	// both delete (the polarity finds itself)
	if (k == K_OK && tx_clen) {
		// keypad letters are upper case; the other radios show them as typed
		if (radio_text_send(tx_comp)) { tx_clen = 0; tx_comp[0] = 0; text_draw(0); }
		else toast(radio_tx_why()[0] ? radio_tx_why() : "Still sending the last one");
		return;
	}
}

static void p25_set(int on)		// Settings > Mode to P25 (or back to FM): the VFO on this frequency
{
	settings[SET_MODE].v = (uint8_t)(on ? 3 : 0);
	settings_apply(SET_MODE);
	if (!radio_is_vfo() && rf.hz) { vfo_clean(); radio_vfo(rf.hz); }
}

// ---- GPS: a sky view of the satellites, their signals and the position ----
// APRS+ (Copyright (C) 2026 Manuel - EA7JRS): the satellites in the colour of their constellation (as the GNSS page of the
// APRS LoRa+ app: GPS green, Galileo blue, BeiDou red, GLONASS grey), solid when they are part of the fix; signal bars;
// 2D / 3D and HDOP; the last position with its age when the fix is lost; metric, nautical or imperial units (OK) and
// the position in degrees or in degrees and minutes (#).
static uint8_t gps_page;			// 0 the satellites and the position, 1 the compass and GO TO (nav.inc)
static void nav_draw(int full); static void nav_key(int k);
static const char *const unit_dist[3] = { " km", " nm", " mi" };
static int ui_units(void)		// 0 metric, 1 nautical, 2 imperial
{
	return saved.x[134] >= 1 && saved.x[134] <= 3 ? saved.x[134] - 1 : settings[SET_HOURS].v ? 0 : 2;	// (saved.x[134]: the units, [135]: the position's format)	// not chosen: by the clock, as before
}
static char *put_dist10(char *p, uint32_t km10)	// a distance from km x 10: "12.3 km" / "6.6 nm" / "7.6 mi"
{
	int u = ui_units();
	uint32_t v = u == 1 ? km10 * 540 / 1000 : u == 2 ? km10 * 621 / 1000 : km10;
	p = put_u(p, v / 10, 1, ' '); *p++ = '.'; p = put_u(p, v % 10, 1, '0');
	return put_s(p, unit_dist[u]);
}
static char *put_speed(char *p, uint32_t kmh10)	// "12 km/h" / "6.5 kn" / "7 mph"
{
	int u = ui_units();
	if (u == 1) { uint32_t k = (kmh10 * 540 + 500) / 1000; p = put_u(p, k / 10, 1, ' '); *p++ = '.'; p = put_u(p, k % 10, 1, '0'); return put_s(p, " kn"); }
	p = put_u(p, (u == 2 ? kmh10 * 621 / 1000 + 5 : kmh10 + 5) / 10, 1, ' ');
	return put_s(p, u == 2 ? " mph" : " km/h");
}
static char *put_coord(char *p, int32_t e5, int lon)	// "36.53000 N" or "36 31.800 N" (006 17.000 W)
{
	uint32_t a = (uint32_t)(e5 < 0 ? -e5 : e5);
	if (saved.x[135] == 1) {
		uint32_t m = a % 100000 * 60;			// minutes x 100000
		p = put_u(p, a / 100000, lon ? 3 : 2, '0'); *p++ = ' ';
		p = put_u(p, m / 100000, 2, '0'); *p++ = '.'; p = put_u(p, (m % 100000 + 50) / 100 > 999 ? 999 : (m % 100000 + 50) / 100, 3, '0');
	} else p = put_fix(p, (int32_t)a, 5);
	return put_s(p, lon ? (e5 < 0 ? " W" : " E") : (e5 < 0 ? " S" : " N"));
}
static color_t gps_sys_color(const gps_sat_t *s)
{
	static const color_t c[5] = { C_GREEN, C_GRAY, C_RED, C_BLUE, RGB(200, 200, 205) };
	return c[GPS_SYS(s) > 4 ? 4 : GPS_SYS(s)];
}
static void gps_draw_part(int full)
{
	char t[80], *p;
	if (gps_page) { nav_draw(full); return; }
	if (full) app_title("GPS");
	// sky: rings for 0, 30 and 60 degrees of elevation, north up. Issue #74: drawn again only when a satellite moves, comes
	// or goes (it is made of filled circles, so each drawing blinks); the same for the signal bars and the legend below
	static uint32_t sky_seen, bars_seen; static int16_t legend_seen = -1;
	uint32_t sky = 2166136261u, bars = 2166136261u;
	for (int i = 0; i < gps.nsat; i++) {
		const gps_sat_t *s = &gps.sat[i];
		sky = (sky ^ (uint32_t)(s->elev | s->az << 8 | (s->snr ? 1u : 0u) << 17 | (uint32_t)(s->sys & GPS_SAT_USED ? 1 : 0) << 18 | (uint32_t)s->sys << 19)) * 16777619u;
		bars = (bars ^ (uint32_t)(s->snr | s->prn << 8 | (uint32_t)s->sys << 16)) * 16777619u;
	}
	sky ^= (uint32_t)gps.nsat << 24; bars ^= (uint32_t)gps.nsat << 24;
	static uint16_t prn_at[32];		// the numbers under the bars: drawn again only when they change
	if (full) { sky_seen = ~sky; bars_seen = ~bars; legend_seen = -1; for (int i = 0; i < 32; i++) prn_at[i] = 0xFFFF; }
	int told = 0;				// the module says which satellites it uses (GSA)? if not, all drawn solid
	for (int i = 0; i < gps.nsat; i++) if (gps.sat[i].sys & GPS_SAT_USED) told = 1;
	int cx = 50, cy = 98, r = 44;
	if (sky != sky_seen) { sky_seen = sky;
	gfx_round(cx - r, cy - r, 2 * r, 2 * r, r, C_CARD, C_BG);
	gfx_round(cx - r * 2 / 3, cy - r * 2 / 3, r * 4 / 3, r * 4 / 3, r * 2 / 3, C_GROUP, C_CARD);
	gfx_round(cx - r / 3, cy - r / 3, r * 2 / 3, r * 2 / 3, r / 3, C_SEP, C_GROUP);
	gfx_text_c(&f_tiny, cx, cy - r + 1, "N", C_DIM, C_CARD);
	static const int16_t sn[16] = { 0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383 };
	for (int pass = 0; pass < 2; pass++)	// the ones in the fix on top
	for (int i = 0; i < gps.nsat; i++) {
		const gps_sat_t *s = &gps.sat[i];
		int in = !told || (s->sys & GPS_SAT_USED);
		if (in != pass) continue;
		int rr = (90 - (s->elev > 90 ? 90 : s->elev)) * r / 90;
		int a = ((s->az + 11) / 22) & 15;			// 16 directions
		int x = cx + rr * sn[a] / 1000, y = cy - rr * sn[(a + 4) & 15] / 1000;
		color_t under = rr > r * 2 / 3 ? C_CARD : rr > r / 3 ? C_GROUP : C_SEP;
		color_t c = s->snr ? gps_sys_color(s) : C_DIM;
		gfx_round(x - 4, y - 4, 8, 8, 4, c, under);
		if (!in) gfx_round(x - 2, y - 2, 4, 4, 2, under, c);	// seen but not in the fix: a ring
	}
	}
	// facts on the right, drawn in one go (issue #74)
	int x = 104, y = 52;
	gfx_item_t it[5]; char bf[5][32]; int ni = 0;
#define GP_ADD(y_, s_, c_) do { strncpy(bf[ni], s_, 31); bf[ni][31] = 0; it[ni] = (gfx_item_t){ &f_small, (int16_t)x, (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
	const char *st = !ui_gps_on() ? "GPS off" : !gps.fix ? (gps.sentences ? "Searching" : "No data") : gps.mode == 2 ? "2D fix" : gps.mode == 3 ? (gps.quality == 2 ? "3D fix +SBAS" : "3D fix") : "Fix";
	GP_ADD(y, st, gps.fix ? (gps.mode == 2 || !gps_good() ? C_ORANGE : C_GREEN) : C_ORANGE);
	p = put_u(t, gps.used, 1, ' '); p = put_s(p, " of "); p = put_u(p, gps.in_view, 1, ' '); put_s(p, " sats");
	GP_ADD(y + 19, t, C_TEXT);
	if (gps.hdop10 && gps.hdop10 < 990) {
		p = put_s(t, "HDOP "); p = put_u(p, gps.hdop10 / 10, 1, ' '); *p++ = '.'; p = put_u(p, gps.hdop10 % 10, 1, '0');
		GP_ADD(y + 38, t, gps.hdop10 <= 20 ? C_TEXT : gps.hdop10 <= 50 ? C_ORANGE : C_RED);
		if (gps.fix) {			// a rough figure: HDOP x 5 m
			p = put_s(t, "about "); p = put_u(p, ui_units() == 2 ? (uint32_t)gps.hdop10 * 164 / 100 : (uint32_t)(gps.hdop10 + 1) / 2, 1, ' '); put_s(p, ui_units() == 2 ? " ft" : " m");
			GP_ADD(y + 57, t, C_DIM);
		}
	}
	if (!gps.fix && gps.had_fix) {		// the last position and how old it is
		p = put_s(t, "Last ");
		if (gps.age_s < 60) { p = put_u(p, gps.age_s, 1, ' '); put_s(p, " s ago"); }
		else if (gps.age_s < 3600) { p = put_u(p, gps.age_s / 60, 1, ' '); put_s(p, " min ago"); }
		else { p = put_u(p, gps.age_s / 3600, 1, ' '); put_s(p, " h ago"); }
		GP_ADD(y + 57, t, C_ORANGE);
	}
	if (gps.have_time) {
		p = put_u(t, gps.hour, 2, '0'); *p++ = ':'; p = put_u(p, gps.minute, 2, '0'); *p++ = ':';
		p = put_u(p, gps.second, 2, '0'); put_s(p, " UTC");
		GP_ADD(y + 76, t, C_DIM);
	}
#undef GP_ADD
	gfx_text_panel(x, y, SAFE_W - x, 96, C_BG, it, ni);
	// signals: a bar for each satellite, by constellation; a column at a time, the bar and the space over it, so the
	// row is never cleared (issue #74)
	if (bars != bars_seen) { bars_seen = bars;
	int n = gps.nsat, pitch = 212 / (n < 12 ? 12 : n), k = 0;
	if (pitch > 14) pitch = 14;
	static int pitch_was;
	if (pitch != pitch_was) { pitch_was = pitch; for (int i = 0; i < 32; i++) prn_at[i] = 0xFFFF; }
	if (!n) gfx_fill(0, 145, SAFE_W, 33, C_BG);
	for (int sys = 0; sys < 5 && n; sys++)
	for (int i = 0; i < n; i++) {
		const gps_sat_t *s = &gps.sat[i];
		if ((GPS_SYS(s) > 4 ? 4 : GPS_SYS(s)) != sys) continue;
		int bx = 4 + k++ * pitch, h = s->snr * 22 / 50;
		if (h > 22) h = 22;
		color_t c = gps_sys_color(s);
		if (told && !(s->sys & GPS_SAT_USED)) c = gfx_blend(c, C_BG, 6);
		gfx_fill(bx, 145, pitch, 167 - 145 - h, C_BG);
		if (h) gfx_fill(bx, 167 - h, pitch - 2, h, c);
		gfx_fill(bx + pitch - 2, 167 - h, 2, h, C_BG);
		gfx_fill(bx, 167, pitch - 2, 1, C_SEP);
		gfx_fill(bx + pitch - 2, 167, 2, 1, C_BG);
		if (k - 1 >= 32 || prn_at[k - 1] != s->prn) {
			if (k - 1 < 32) prn_at[k - 1] = (uint16_t)s->prn;
			gfx_fill(bx, 168, pitch, 10, C_BG);
			if (pitch >= 10) { char d[3] = { (char)('0' + s->prn % 100 / 10), (char)('0' + s->prn % 10), 0 }; tiny_num(bx + (pitch - 9) / 2, 170, d, C_DIM); }
		}
	}
	if (n) gfx_fill(4 + k * pitch, 145, SAFE_W - 4 - k * pitch, 33, C_BG);
	for (int i = k; i < 32; i++) prn_at[i] = 0xFFFF;
	}
	// position card
	if (full) gfx_round(CARD_X, 178, CARD_W, 112, 14, C_CARD, C_BG);
	const char *lab[6] = { "Latitude", "Longitude", "Grid", "Altitude", "Speed", "Course" };
	int have = gps.fix || gps.had_fix;
	color_t vc = gps.fix ? C_TEXT : C_DIM;
	gfx_item_t pv[12]; char pb[6][32];	// the labels and the values, drawn in one go (issue #74)
	for (int i = 0; i < 6; i++) {
		int yy = 180 + i * 18;
		pv[i] = (gfx_item_t){ &f_small, 16, (int16_t)yy, C_DIM, lab[i] };
		p = t;
		if (!have) put_s(p, "--");
		else if (i == 0) put_coord(p, gps.lat_e5, 0);
		else if (i == 1) put_coord(p, gps.lon_e5, 1);
		else if (i == 2) geo_locator(gps.lat_e5, gps.lon_e5, 8, t);	// Maidenhead locator, 8 characters (IM66um52)
		else if (i == 3) {
			if (!gps.fix || !gps.alt_ok) put_s(p, gps.fix ? "2D: none" : "--");
			else if (ui_units() == 2) { p = put_fix(p, gps.alt_dm * 328 / 1000, 0); put_s(p, " ft"); }
			else { p = put_fix(p, gps.alt_dm / 10, 0); put_s(p, " m"); }
		}
		else if (!gps.fix) put_s(p, "--");
		else if (i == 4) put_speed(p, gps.speed_kmh10);
		else if (!gps.have_course) put_s(p, "--");
		else {				// true course; stopped: the one of the last movement, dimmed
			static const char *const pt[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
			int c = (gps.course10 + 5) / 10 % 360;
			p = put_u(p, (uint32_t)c, 3, '0'); p = put_s(p, " T  "); put_s(p, pt[(c * 2 + 45) / 90 % 8]);
		}
		strncpy(pb[i], t, 31); pb[i][31] = 0;
		pv[6 + i] = (gfx_item_t){ &f_small, (int16_t)(204 - gfx_text_w(&f_small, pb[i])), (int16_t)yy, i == 5 && !gps.speed_kmh10 ? C_DIM : vc, pb[i] };
	}
	gfx_text_panel(16, 180, 190, 6 * 18, C_CARD, pv, 12);
	// the constellations and the keys
	int lk = !ui_gps_on() ? 2 : gps.sentences != 0;	// 1.5 (Discord: where is GPS on?): off says how to turn it on
	if (legend_seen == lk) return;
	legend_seen = (int16_t)lk;
	gfx_fill(0, 290, SAFE_W, 18, C_BG);
	if (lk == 2) gfx_text_c(&f_tiny, SAFE_W / 2, 291, "GPS is off: * turns it on", C_ORANGE, C_BG);
	else if (!gps.sentences) gfx_text_c(&f_tiny, SAFE_W / 2, 291, "No data from the GPS yet", C_DIM, C_BG);
	else {
		static const char *const nm[4] = { "GPS", "GLO", "BDS", "GAL" };
		static const color_t nc[4] = { C_GREEN, C_GRAY, C_RED, C_BLUE };
		int lx = 6;
		for (int i = 0; i < 4; i++) { gfx_round(lx, 295, 6, 6, 3, nc[i], C_BG); gfx_text(&f_tiny, lx + 8, 291, nm[i], C_DIM, C_BG); lx += 10 + gfx_text_w(&f_tiny, nm[i]) + 4; }
		gfx_round(SAFE_W - 20, 295, 6, 6, 3, C_TEXT, C_BG); gfx_round(SAFE_W - 10, 295, 6, 6, 3, C_SEP, C_BG);	// page 1 of 2 (Down: the compass)
	}
}
static void gps_draw(void) { gps_draw_part(1); }
static void gps_key(int k)
{
	if (k == K_UP || k == K_DOWN || k == K_P1 || k == K_P2) { gps_page ^= 1; gps_draw_part(1); return; }
	if (gps_page) { nav_key(k); return; }
	static const char *const un[3] = { "Metric: km, m, km/h", "Nautical: nm, m, knots", "Imperial: mi, ft, mph" };
	if (k == K_OK) { saved.x[134] = (uint8_t)((ui_units() + 1) % 3 + 1); settings_dirty(); gps_draw_part(0); toast(un[ui_units()]); }
	else if (k == K_HASH) { saved.x[135] ^= 1; settings_dirty(); gps_draw_part(0); toast(saved.x[135] ? "Degrees and minutes" : "Decimal degrees"); }
	else if (k == K_STAR) {			// 1.5: the GPS on or off from here too (Settings > Scan & more > GPS)
		settings[SET_GPS].v ^= 1; *slot(SET_GPS) = settings[SET_GPS].v; settings_dirty(); settings_apply(SET_GPS);
		status_bar(); gps_draw_part(0); toast(ui_gps_on() ? "GPS on: a fix takes a minute" : "GPS off");
	}
}

// ---- clock: the time, the date and a stopwatch ----
// (Copyright (C) 2026 Manuel - EA7JRS.) Seconds, the day of the week, UTC beside the local time, where the time
// comes from and how long ago, and a page to type it when there is no GPS (Down).
static int32_t days_from_civil(int y, int m, int d); static void civil_from_days(int32_t z, int *y, int *m, int *d);
static int dst_at(int z, int y, int32_t utc); static void local_time(void);
static uint8_t ck_set, ck_n; static char ck_dig[11];
static void clock_set_draw(int full)
{
	char t[24];
	if (full) {
		app_title("Set the time");
		gfx_round(CARD_X, 56, CARD_W, 116, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 182, "Your local time, then the date:", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 198, "hour, minute, day, month, year", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, "OK: set (the time alone will do)", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 238, "*: delete   Up: back to the clock", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "The GPS sets it by itself", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "when it has the time", C_DIM, C_BG);
	}
	gfx_fill(12, 60, 198, 108, C_CARD);
	for (int i = 0; i < 4; i++) t[i + (i >= 2)] = i < ck_n ? ck_dig[i] : '-';
	t[2] = ':'; t[5] = 0;
	gfx_text_c(&f_freq, SAFE_W / 2, 66, t, ck_n >= 4 ? C_TEXT : C_ORANGE, C_CARD);
	for (int i = 0; i < 6; i++) t[i + i / 2] = 4 + i < ck_n ? ck_dig[4 + i] : '-';
	t[2] = t[5] = '/'; t[8] = 0;
	gfx_text_c(&f_med, SAFE_W / 2, 122, t, ck_n > 4 ? (ck_n == 10 ? C_TEXT : C_ORANGE) : C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, "day / month / year", C_DIM, C_CARD);
}
static int clock_set_apply(void)	// the local time typed, to UTC
{
	int z = settings[SET_TZ].v < NTZ ? settings[SET_TZ].v : 8;
	int hh = (ck_dig[0] - '0') * 10 + ck_dig[1] - '0', mi = (ck_dig[2] - '0') * 10 + ck_dig[3] - '0';
	if (ck_n != 4 && ck_n != 10) return 0;
	if (hh > 23 || mi > 59) return 0;
	int dated = ck_n == 10;
	int dd = dated ? (ck_dig[4] - '0') * 10 + ck_dig[5] - '0' : (int)xbits(43, 11, 5), mo = dated ? (ck_dig[6] - '0') * 10 + ck_dig[7] - '0' : (int)xbits(43, 7, 4);
	int yy = dated ? (ck_dig[8] - '0') * 10 + ck_dig[9] - '0' : (int)xbits(43, 0, 7);
	int known = yy >= 24 && yy < 80 && mo >= 1 && mo <= 12 && dd >= 1 && dd <= 31;
	if (dated && !known) return 0;
	int y = 2000 + (known ? yy : 26);
	int32_t loc = days_from_civil(y, known ? mo : 1, known ? dd : 1) * 1440 + hh * 60 + mi;
	int32_t utc = loc - tz_off(z);
	utc -= (known ? dst_at(z, y, utc - 60) : 0) * 60;	// (summer time, as it would be an hour before: right except in the hour of the change)
	int32_t ud = utc >= 0 ? utc / 1440 : (utc - 1439) / 1440, um = utc - ud * 1440;
	int uy, umo, udd;
	civil_from_days(ud, &uy, &umo, &udd);
	return gps_set_time(GPS_TIME_HAND, dated ? uy : 0, umo, udd, (int)(um / 60), (int)(um % 60), 0);
}
// a centred line of text painted once over the full width (issue #74: no clearing first)
static void line_c(const font_t *f, int py, int ph, int ty, const char *t, color_t fg) { gfx_text_box(f, 0, py, SAFE_W, ph, (SAFE_W - gfx_text_w(f, t)) / 2, ty - py, t, fg, C_BG); }
static void clock_part(int full)
{
	char t[80], *p;
	if (ck_set) { clock_set_draw(full); return; }
	if (full) app_title("Clock");
	time_text(t);
	// issue #74: each line painted once with its background, not cleared first (the time redraws every second)
	int w = gfx_text_w(&f_freq, t), x0 = (SAFE_W - w - (time_known ? 30 : 0)) / 2;
	char sx[4] = ""; if (time_known) *put_u(sx, gps.second, 2, '0') = 0;	// the seconds
	{ gfx_item_t it[2] = { { &f_freq, (int16_t)x0, 56, C_TEXT, t }, { &f_small, (int16_t)(x0 + w + 6), 76, C_DIM, sx } };
	  gfx_text_panel(0, 56, SAFE_W, 44, C_BG, it, time_known ? 2 : 1); }
	if (time_known) {
		static const char *mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		static const char *const wd[7] = { "Sat", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri" };	// (1 Jan 2000 was a Saturday)
		static const char *const std[] = { "HST", "AKST", "PST", "MST", "MST", "CST", "EST", "AST", "UTC", "GMT", "CET",
			"EET", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACST", "AEST", "AEST", "NZST", "NST", "BRT", "AZOT", "SAST", "UTC" };
		static const char *const sum[] = { "HST", "AKDT", "PDT", "MDT", "MST", "CDT", "EDT", "ADT", "UTC", "BST", "CEST",
			"EEST", "MSK", "GST", "IST", "ICT", "CST", "AWST", "JST", "ACDT", "AEDT", "AEST", "NZDT", "NDT", "BRT", "AZOST", "SAST", "UTC" };
		int z = settings[SET_TZ].v < NTZ ? settings[SET_TZ].v : 8;
		p = t;
		if (lt_day) {
			int32_t dn = days_from_civil(2000 + lt_year, lt_month, lt_day);
			p = put_s(p, wd[((dn % 7) + 7) % 7]); *p++ = ' ';
			p = put_u(p, lt_day, 1, ' '); *p++ = ' '; p = put_s(p, mon[(lt_month + 11) % 12]); p = put_s(p, " 20"); p = put_u(p, lt_year, 2, '0'); p = put_s(p, "  ");
		} else p = put_s(p, "No date yet  ");
		if (z == TZ_CUSTOM) put_utc_off(p, tz_custom()); else put_s(p, lt_dst ? sum[z] : std[z]);
		line_c(&f_small, 100, 21, 102, t, C_DIM);
		p = put_s(t, "UTC "); p = put_u(p, gps.hour, 2, '0'); *p++ = ':'; p = put_u(p, gps.minute, 2, '0'); *p++ = ':'; *put_u(p, gps.second, 2, '0') = 0;
		line_c(&f_small, 121, 20, 121, t, C_TEXT);
		// where it comes from, and how long it has run by itself
		static const char *const src[4] = { "", "From the GPS", "From another station", "Set by hand" };
		p = put_s(t, src[gps.time_src & 3]);
		uint32_t a = gps.time_age_s;
		if (gps.time_src == GPS_TIME_GPS && a < 3) p = put_s(p, ", in step");
		else if (a < 90) { p = put_s(p, ", "); p = put_u(p, a, 1, ' '); p = put_s(p, " s ago"); }
		else if (a < 5400) { p = put_s(p, ", "); p = put_u(p, a / 60, 1, ' '); p = put_s(p, " min ago"); }
		else { p = put_s(p, ", "); p = put_u(p, a / 3600, 1, ' '); p = put_s(p, " h ago"); }
		*p = 0;
		line_c(&f_tiny, 141, 15, 141, t, gps.time_src == GPS_TIME_GPS && a < 3 ? C_GREEN : C_ORANGE);
	} else {
		line_c(&f_small, 100, 21, 102, "No time yet", C_DIM);
		line_c(&f_tiny, 121, 20, 124, "It comes from the GPS,", C_DIM);
		line_c(&f_tiny, 141, 15, 141, "or press Down to type it", C_DIM);
	}
	if (full) {
		gfx_round(CARD_X, 162, CARD_W, 90, 14, C_CARD, C_BG);
		gfx_text(&f_small, 16, 168, tm_mode ? "TIMER" : "STOPWATCH", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 260, tm_mode ? "0-9 minutes  OK start/stop  # stopwatch" : "OK: start/stop  *: reset  #: timer", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, "Down: set the time by hand", C_DIM, C_BG);
	}
	gfx_item_t sw = { &f_freq, 16, 190, C_TEXT, t };	// issue #74: painted once, not cleared first
	if (tm_mode) {
		uint32_t s = (tm_run || tm_ms) ? (tm_ms + 999) / 1000 : tm_set * 60;
		p = put_u(t, s / 60, 2, '0'); *p++ = ':'; put_u(p, s % 60, 2, '0');
		sw.fg = tm_alarm ? C_RED : tm_run ? C_GREEN : C_TEXT;
	} else {
		uint32_t s = sw_ms / 1000;
		p = put_u(t, s / 60, 2, '0'); *p++ = ':'; p = put_u(p, s % 60, 2, '0'); *p++ = '.'; put_u(p, (sw_ms % 1000) / 100, 1, '0');
		sw.fg = sw_run ? C_GREEN : C_TEXT;
	}
	gfx_text_panel(16, 190, 190, 46, C_CARD, &sw, 1);
}
static void clock_draw(void) { clock_part(1); }

// ---- tools: key test, battery, about ----

static const char *const key_names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
	"OK", "Back", "Up", "Down", "P1", "P2", "SK1", "SK2", "PTT" };
static uint32_t keys_seen;
static int key_now;
static void keytest_draw(void)
{
	app_title("Key test");
	for (int k = 1; k < K_COUNT; k++) {
		int i = k - 1, x = 8 + (i % 4) * 52, y = 54 + (i / 4) * 36;
		color_t c = k == key_now ? C_GREEN : (keys_seen >> k) & 1 ? C_BLUE : C_CARD;
		gfx_round(x, y, 48, 31, 10, c, C_BG);
		gfx_text_c(&f_small, x + 24, y + 7, key_names[k], C_TEXT, c);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "Blue: worked   Back 3 times: exit", C_DIM, C_BG);
}

static uint32_t raw_ms;
void ui_key_raw(int k)
{
	if (k != raw_key) { raw_key = k; raw_ms = 0; lock_fired = 0; }
	if (screen != S_APP || app_id != A_KEYTEST) return;
	if (k != key_now) { key_now = k; if (k) keys_seen |= 1u << k; keytest_draw(); }
}

// ---- lists: iOS grouped rows (channels, zones, weather) ----
#define LROWS 5
#define LROW_H 44
#define LIST_Y 52
typedef void (*row_fn)(int i, char *left, char *right);
static int lst_i, lst_top, lst_n, lst_small;
static uint32_t lst_dim;		// rows whose name is drawn dimmed (a bit each)
static row_fn lst_row;
static void (*lst_icon)(int i, int x, int y, color_t bg);	// APRS+: a picture at the left of each row (0 none)
static int lst_icon_w;
// 1.5 (Discord, Eric): a thin chevron for "more", in place of the font's ">": 6 x 11 pixels, each with its alpha (0-15)
static void chevron(int x, int y, color_t c, color_t bg)
{
	static const uint32_t a[11] = { 0x150000, 0x5f6000, 0x0bf400, 0x01ce20, 0x002ec1, 0x0007f6, 0x002ec1, 0x01ce20, 0x0bf400, 0x5f6000, 0x150000 };
	color_t row[6];
	for (int j = 0; j < 11; j++) {
		for (int k = 0; k < 6; k++) row[k] = gfx_blend(c, bg, (a[j] >> (20 - 4 * k)) & 15);
		gfx_row(x, y + j, row, 6);
	}
}
static void list_row(int i)
{
	int r = i - lst_top;
	if (r < 0 || r >= LROWS || i >= lst_n) return;
	int y = LIST_Y + r * LROW_H, sel = i == lst_i, last = i + 1 >= lst_n || r + 1 >= LROWS;
	color_t bg = sel ? C_SELBG : C_CARD;
	char a[64], b[64];	// 1.3: room to spare (24 each was enough only by a few characters for some rows)
	a[0] = b[0] = 0;
	lst_row(i, a, b);
	gfx_round_tb(6, y, 208, LROW_H, 14, C_CARD, C_BG, r == 0, last);
	if (sel) gfx_round(8, y + 2, 204, LROW_H - 4, 12, C_SELBG, C_CARD);
	color_t nc = SEL_TX(i < 32 && (lst_dim >> i & 1) ? C_DIM : C_TEXT, sel);
	int more = b[0] == '>' && !b[1], wb = more ? 6 : gfx_text_w(&f_small, b), tx = 16;	// 1.5: ">" is the chevron
	if (lst_icon) { lst_icon(i, 14, y + (LROW_H - lst_icon_w) / 2, bg); tx = 14 + lst_icon_w + 6; }
	if (!lst_small && gfx_text_w(&f_med, a) + wb + 14 <= 204 - tx) gfx_text(&f_med, tx, y + 10, a, nc, bg);
	else gfx_text(&f_small, tx, y + 12, a, nc, bg);	// long: the smaller font so the two never meet
	if (more) chevron(198, y + (LROW_H - 11) / 2, sel ? C_SELTX : C_DIM, bg);
	else gfx_text_r(&f_small, 204, y + 12, b, sel ? C_SELTX : C_DIM, bg);
	if (!sel && !last && i + 1 != lst_i) gfx_fill(16, y + LROW_H - 1, 190, 1, C_SEP);
}
static void list_draw(const char *title, const char *hint)
{
	app_title(title);
	int rows = lst_n - lst_top < LROWS ? lst_n - lst_top : LROWS;
	if (rows > 0) gfx_round(6, LIST_Y, 208, rows * LROW_H, 14, C_CARD, C_BG);
	for (int i = lst_top; i < lst_top + rows; i++) list_row(i);
	gfx_text_c(&f_tiny, SAFE_W / 2, LIST_Y + LROWS * LROW_H + 8, hint, C_DIM, C_BG);
}
static void empty_card(int icon, color_t col, const char *l1, const char *l2) { empty_card_at(LIST_Y, icon, col, l1, l2, 0); }
static int list_key(int k)		// 1 when the whole list needs drawing again
{
	int old = lst_i;
	if (!lst_n) return 0;
	if (k == K_DOWN) lst_i = (lst_i + 1) % lst_n;
	else if (k == K_UP) lst_i = (lst_i + lst_n - 1) % lst_n;
	else return 0;
	if (lst_i < lst_top || lst_i >= lst_top + LROWS) { lst_top = lst_i < lst_top ? lst_i : lst_i - LROWS + 1; return 1; }
	list_row(old); list_row(lst_i);
	return 0;
}
static void list_set(int n, int sel, row_fn f)
{
	lst_n = n; lst_row = f; lst_small = 0; lst_icon = 0; lst_dim = 0;
	lst_i = sel < n ? sel : 0;
	lst_top = lst_i >= LROWS ? lst_i - LROWS + 1 : 0;
}

#include "extras.inc"
#include "cwb.inc"

// ---- channels and zones ----
static int ch_zone;
static void ch_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ch_zone, i);
	strncpy(a, c->name, 11); a[11] = 0;
	char *p = put_freq(b, c->rx, 3);
	static const char *const dtag[9] = { "", " DMR", " NXDN", " P25", " NXDN", " D", " YSF", " M17", " DS" };	// EA7JRS: which mode (it showed " D")
	if (c->digital) p = put_s(p, dtag[c->digital <= 8 ? c->digital : 5]);
	if (radio_chan_skip(ch_zone, i)) put_s(p, "  skip");	// 1.3: left out of scans (4 changes it)
}
// 1.1.3: the zones the list shows (zmap): WaveX's own unless Settings hides it, Memories and Repeaters only with
// channels in them (GitHub #18: the zones that come with WaveX should go), old radio zones unless hidden (radio.c)
static uint8_t zmap[200]; static int zmap_n;
static int zone_shown(int z) { if (z == 0) return !settings[SET_ZWX].v; if (z == 1 || z == 2) return zone_len(z) > 0; return 1; }
int ui_zone_shown(int z) { return zone_shown(z); }	// 1.4.1: the PC lists the zones as the ZONES app does
static void zmap_build(void) { zmap_n = 0; for (int z = 0; z < zone_count() && zmap_n < 200; z++) if (zone_shown(z)) zmap[zmap_n++] = (uint8_t)z; if (!zmap_n) zmap[zmap_n++] = 0; }
static int zmap_pos(int z) { for (int i = 0; i < zmap_n; i++) if (zmap[i] == z) return i; return 0; }
static int zmap_step(int z, int d) { zmap_build(); int p = zmap_pos(z); return zmap[(p + d + zmap_n) % zmap_n]; }
static void zone_row(int i, char *a, char *b)
{
	int z = i < zmap_n ? zmap[i] : 0;
	strncpy(a, zone_name(z), 14); a[14] = 0;
	char *p = put_u(b, (uint32_t)zone_len(z), 1, ' ');
	put_s(p, zone_is_codeplug(z) ? " ch  old" : " ch");
}
// 1.3: channel mode. A box at the left of each zone: ticked (0 in the list), the zone is one of those Up / Down and
// the knob run through on the home screen, and that "My zones" scans
#define ZTICK_W 14
static void zone_tick_icon(int i, int x, int y, color_t bg)
{
	int z = i < zmap_n ? zmap[i] : 0;
	if (radio_zone_ch(z)) {
		gfx_round(x, y, ZTICK_W, ZTICK_W, 4, C_GREEN, bg);
		for (int k = 0; k < 3; k++) gfx_fill(x + 3 + k, y + 7 + k, 2, 2, C_BG);		// the tick: a short stroke down,
		for (int k = 0; k < 5; k++) gfx_fill(x + 6 + k, y + 8 - k, 2, 2, C_BG);		// a longer one up
	} else {
		gfx_round(x, y, ZTICK_W, ZTICK_W, 4, C_DIM, bg);
		gfx_round(x + 2, y + 2, ZTICK_W - 4, ZTICK_W - 4, 3, bg, C_DIM);
	}
}
static void zones_list_set(int sel) { list_set(zmap_n, sel, zone_row); lst_icon = zone_tick_icon; lst_icon_w = ZTICK_W; }
static char ch_title[24];
static int ch_edit, ch_tap = -1, ch_tapi; static char ch_name[12]; static uint32_t ch_tap_ms;
static void channels_open(int z)
{
	ch_zone = z;
	list_set(zone_len(z), z == radio_zone() && !radio_is_vfo() ? radio_index() : 0, ch_row);
	strncpy(ch_title, zone_name(z), 16); ch_title[16] = 0;
}
static void channels_draw(void)
{
	if (ch_edit) { app_title("Rename"); gfx_round(CARD_X, 120, CARD_W, 40, 12, C_CARD, C_BG); gfx_text(&f_med, 16, 128, ch_name[0] ? ch_name : "", C_TEXT, C_CARD);
		gfx_fill(16 + gfx_text_w(&f_med, ch_name) + 1, 130, 2, 20, C_BLUE);
		gfx_text_c(&f_tiny, SAFE_W / 2, 180, "Letters on 2-9, 0 space", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 196, "OK: save   Back: delete / leave", C_DIM, C_BG); return; }
	list_draw(ch_title, ch_zone == ZONE_MEM ? (lst_n ? (dmr_offer[0] ? "8: save the shared channel" : "OK  *:del  #:name  0:share  4:skip") : "Tools > Save VFO adds channels")
		: zone_is_mine(ch_zone) ? (lst_n ? "#: edit  5: add  *: del  2 8: move" : "5: add a channel here") : ch_zone == 0 ? "OK: listen  4: scan skip  1: find" : "OK: listen  P1 P2: zone  1: find");
}
static int zdel_z = -1;		// 1.1.3: * twice deletes a zone of yours (the second within 3 s: del_ms)
// 1.3: one of your zones renamed on the radio (7 in the zone list): letters on the keys as for a channel's name
static int zr_on, zr_z; static char zr_buf[17];
static void multitap(char *s, int max, int k);
static void zren_draw(void)
{
	char t[80], *p = put_s(t, zr_buf); put_s(p, "_");
	app_title("Zone name");
	gfx_round(CARD_X, 70, CARD_W, 70, 14, C_CARD, C_BG);
	gfx_text_c(gfx_text_w(&f_med, t) <= CARD_W - 16 ? &f_med : &f_small, SAFE_W / 2, 94, t, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9: letters   #: delete", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: save   Back: leave it", C_DIM, C_BG);
}
static void zones_draw(void)
{
	if (zr_on) { zren_draw(); return; }
	int z = lst_n && lst_i < zmap_n ? zmap[lst_i] : -1;
	list_draw("Zones", z >= 0 && zone_is_mine(z) ? (zdel_z == z ? "* again: delete this zone" : "OK 0tick #new *del 7name")
		: z >= 0 && zone_is_codeplug(z) ? "OK open  0 tick  5 copy" : "OK open  0 tick  # new zone");
}

// ---- scan ----
static void scan_draw_part(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Scan");
		gfx_round(83, 58, 54, 54, 14, C_RED, C_BG);
		gfx_icon(95, 70, icons[IC_SCAN], ICON_SIZE, C_WHITE, C_RED);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "OK: start / stop   Up/Down: next", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Home: # scan, * skips a channel", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 124, CARD_W, 130, 14, C_CARD, C_BG);
	if (radio_is_vfo()) { p = put_s(t, "VFO band, "); p = put_s(p, v_step[settings[SET_STEP].v]); put_s(p, " steps"); }
	else { p = put_s(t, "Zone "); strncpy(p, zone_name(radio_zone()), 14); p[14] = 0; }
	gfx_text(&f_small, 16, 132, t, C_DIM, C_CARD);
	gfx_text(&f_med, 16, 156, rv.name, C_TEXT, C_CARD);
	put_freq(t, rv.hz, 4);
	gfx_text(&f_big, 16, 182, t, rv.rx ? C_GREEN : C_TEXT, C_CARD);
	p = put_s(t, radio_scanning() ? (rv.rx ? "Stopped on a signal" : "Scanning...") : "Not scanning");
	gfx_text(&f_small, 16, 222, t, radio_scanning() ? (rv.rx ? C_GREEN : C_ORANGE) : C_DIM, C_CARD);
}

#include "scope.inc"	// the band scope

#include "weather.inc"	// the Weather app and SAME

// ---- broadcast FM (SK2 anywhere) ----
static int fm_rssi, fm_stereo, fm_chip = -1;
// RDS: the call letters (from the PI code, the first thing a station sends) big, then its name and text; only this
// part is drawn again as the pieces come in
static void fm_draw_rds(void)
{
	const char *ps, *rt, *call = bcast_call();
	char a[80], b[80], *p;
	bcast_rds(&ps, &rt);
	if (settings[SET_TZ].v > 7) call = "";	// 1.3: call letters come out of the PI code only in the US (its time zones)
	char pst[9]; int n = 0; for (int i = 0; i < 8 && ps[i]; i++) pst[n++] = ps[i]; while (n && pst[n - 1] == ' ') n--; pst[n] = 0;
	const char *pss = pst; while (*pss == ' ') pss++;
	a[0] = b[0] = 0;
	if (fm_on) {
		if (call[0] && pss[0] && !memcmp(pss, call, strlen(call))) put_s(a, pss);	// the name already starts with the letters
		else if (call[0]) { p = put_s(a, call); if (pss[0]) { p = put_s(p, "  "); put_s(p, pss); } }
		else put_s(a, pss);
		strncpy(b, rt, 47); b[47] = 0;
		n = (int)strlen(b); while (n && b[n - 1] == ' ') b[--n] = 0;
	}
	gfx_fill(CARD_X + 8, 196, CARD_W - 16, 44, C_CARD);
	if (a[0]) { if (gfx_text_w(&f_med, a) <= SAFE_W - 24) gfx_text_c(&f_med, SAFE_W / 2, 197, a, C_TEXT, C_CARD); else text_fit(&f_med, 12, 197, a, C_TEXT, C_CARD, SAFE_W - 10); }
	else if (fm_on) {	// 1.5: how much RDS the chip hears here, so a station with none can be told from a weak one
		uint16_t g = 0, c = 0; bcast_rds_counts(&g, &c);
		if (!g) put_s(a, "Waiting for RDS: none heard yet");
		else { p = put_s(a, "Waiting for RDS: "); p = put_u(p, g, 1, ' '); p = put_s(p, " heard, "); p = put_u(p, c, 1, ' '); put_s(p, " usable"); }
		gfx_text_c(&f_tiny, SAFE_W / 2, 202, a, C_SEP, C_CARD);
	}
	if (b[0]) { if (gfx_text_w(&f_tiny, b) <= SAFE_W - 28) gfx_text_c(&f_tiny, SAFE_W / 2, 224, b, C_DIM, C_CARD); else text_fit(&f_tiny, 14, 224, b, C_DIM, C_CARD, 206); }
}
static void fm_draw_part(int full)
{
	char t[80], *p;
	if (full) {
		app_title("FM radio");
		gfx_round(83, 58, 54, 54, 14, C_PINK, C_BG);
		gfx_icon(95, 70, icons[IC_FM], ICON_SIZE, C_WHITE, C_PINK);
		if (fm_list) {
			gfx_text_c(&f_tiny, SAFE_W / 2, 254, "Up/Down: pick   OK or 1-9: tune", C_DIM, C_BG);
			gfx_text_c(&f_tiny, SAFE_W / 2, 270, "*: delete   Back: close", C_DIM, C_BG);
		} else {
			gfx_text_c(&f_tiny, SAFE_W / 2, 254, "Up/Down: seek   P1/P2: 0.1 MHz", C_DIM, C_BG);
			gfx_text_c(&f_tiny, SAFE_W / 2, 270, "0-9: type 1011 or 999   OK: on / off", C_DIM, C_BG);
			gfx_text_c(&f_tiny, SAFE_W / 2, 286, "#: save   *: presets   SK2: stop", C_DIM, C_BG);
		}
	}
	gfx_round(CARD_X, 120, CARD_W, 124, 14, C_CARD, C_BG);
	if (fm_list) {	// the presets, two columns of five
		int n = fmp_count(saved.x + 166);
		if (!n) gfx_text_c(&f_small, SAFE_W / 2, 170, "No presets: # saves one", C_DIM, C_CARD);
		for (int i = 0; i < n; i++) {
			int f = fmp_get(saved.x + 166, i);
			p = put_u(t, (uint32_t)(i + 1), 1, ' '); p = put_s(p, "  "); p = put_u(p, (uint32_t)f / 10, 1, ' '); *p++ = '.'; p = put_u(p, (uint32_t)f % 10, 1, '0'); *p = 0;
			gfx_text(&f_small, CARD_X + 14 + i / 5 * 110, 128 + i % 5 * 22, t, i == fm_sel ? C_ORANGE : (uint32_t)f * 100 == fm_khz ? C_GREEN : C_TEXT, C_CARD);
		}
		return;
	}
	if (fm_chip == 0) {
		gfx_text_c(&f_small, SAFE_W / 2, 150, "The FM chip didn't answer", C_ORANGE, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 176, "Tools > Radio check shows the details", C_DIM, C_CARD);
		return;
	}
	if (fm_n) {	// typing: the digits so far, the decimal point before the last one
		int want = fm_dig[0] == '1' ? 4 : 3;	// the places still to type show as dashes
		p = t;
		for (int i = 0; i < want; i++) { if (i == want - 1) *p++ = '.'; *p++ = i < fm_n ? fm_dig[i] : '-'; }
		*p = 0;
	} else { p = put_u(t, fm_khz / 1000, 1, ' '); *p++ = '.'; p = put_u(p, (fm_khz % 1000) / 100, 1, '0'); }
	int w = gfx_text_w(&f_freq, t), x0 = (SAFE_W - w - 40) / 2;
	gfx_round(CARD_X + 4, 126, CARD_W - 8, 60, 10, C_CARD, C_CARD);
	gfx_text(&f_freq, x0, 130, t, fm_n ? C_ORANGE : fm_on ? C_TEXT : C_DIM, C_CARD);
	gfx_text(&f_small, x0 + w + 6, 150, "MHz", C_DIM, C_CARD);
	if (fm_on) {
		p = put_s(t, fm_stereo ? "Stereo   signal " : "Mono   signal ");
		p = put_u(p, (uint32_t)fm_rssi, 1, ' ');
		if (bcast_pi()) {		// 1.3: the station's PI code (GitHub #34)
			static const char hx[] = "0123456789ABCDEF"; uint16_t pi = bcast_pi();
			p = put_s(t, fm_stereo ? "Stereo  " : "Mono  "); p = put_u(p, (uint32_t)fm_rssi, 1, ' '); p = put_s(p, "   PI ");
			for (int k = 12; k >= 0; k -= 4) *p++ = hx[(pi >> k) & 15];
			*p = 0;
		}
	} else put_s(t, "Off");
	gfx_text_c(&f_small, SAFE_W / 2, 176, t, fm_on ? C_GREEN : C_DIM, C_CARD);
	fm_draw_rds();
}
static void fm_toggle(void)
{
	if (fm_on) { bcast_off(); fm_on = 0; radio_hold(0); }
	else {
		radio_hold(1);
		fm_on = bcast_on(fm_khz);
		fm_chip = fm_on;
		if (!fm_on) radio_hold(0);
	}
	if (screen == S_APP && app_id == A_FM) fm_draw_part(0);
	else if (screen == S_HOME) { home_name(); if (!fm_on && fm_chip == 0) toast("FM chip didn't answer"); }
	else toast(fm_on ? "FM radio on" : "FM radio off");
}

// The FM button (SK2, below PTT): a full switch, not a toggle in the background. Off: open the FM radio screen and
// play. On: stop and go back to the home screen.
static uint8_t fm_from_key;		// the FM screen was opened by the button: Back goes home, not to the apps
static void open_app(int id);
static void fm_button(void)
{
	if (!fm_on) {
		open_app(A_FM);
		fm_from_key = 1;
		fm_toggle();
		if (!fm_on) fm_draw_part(1);	// the chip didn't answer: the screen says so
	} else {
		fm_toggle();
		fm_from_key = 0;
		screen = S_HOME; home_draw();
	}
}

// The mode button (SK1, the first below PTT): Channel -> VFO FM -> SSB -> P25 -> DMR -> NXDN -> NXDN96 -> YSF -> M17 ->
// D-STAR -> dPMR -> Channel (1.1.3: the whole 1.1.1 cycle again; 1.1.2 had cut it to four modes).
// Each step keeps the frequency; the VFO's mode is Settings > Mode, so it is saved like any setting.
static int chan_zone(void)	// a zone with channels: the radio's own, else the first that has any; -1 none
{
	if (zone_len(radio_zone())) return radio_zone();
	for (int z = 0; z < zone_count(); z++) if (zone_len(z)) return z;
	return -1;
}
static void ch_note(void)	// 1.3: "CH" and the zone: the step of the mode button's round that is the channels
{
	char t[40], *p = put_s(t, "CH  "); strncpy(p, zone_name(radio_zone()), 16); p[16] = 0;
	toast_c(t, C_TEAL);
}
static void to_channels(void)
{
	int z = chan_zone();
	settings[SET_MODE].v = 0; settings_apply(SET_MODE);	// the VFO keeps FM for next time
	if (z < 0) { toast("No channels loaded"); return; }
	if (z == radio_zone()) radio_toggle_vfo(); else radio_select(z, 0);
}
static void mode_button(void)
{
	int was = 0, entered = 0;
	if (rv.scan) radio_scan(0);
	if (!radio_is_vfo()) {				// a channel: the VFO in FM on its frequency, clean (1.3)
		entered = 1;
		was = vfo_clean();
		settings[SET_MODE].v = 0;
		radio_set_dmr(0, settings[SET_CC].v, settings[SET_TS].v + 1, TG_OF(settings[SET_TG].v));	// (on a channel: no retune)
		saved.v[SET_MODE] = 0; settings_dirty();
		radio_toggle_vfo();
	} else {
		// 1.1.3: every mode again, as in 1.1.1 (1.1.2's short cycle hid YSF, M17, D-STAR, dPMR and SSB: GitHub #12):
		// FM, AM (1.3), SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR, dPMR, then back to the channels
		static const int8_t next[11] = { 10, 2, 4, 1, 6, -1, 7, 8, 5, 3, 9 };	// by Settings' Mode value
		int m = settings[SET_MODE].v;
		int nx = m >= 0 && m < 11 ? next[m] : 0;
		if (rf_is_air(rv.hz)) nx = -1;		// 1.3.1: the air band is AM only (the radio hears it as AM in any mode): back to the channels
		if (nx < 0) { to_channels(); home_draw(); if (!radio_is_vfo()) ch_note(); return; }
		settings[SET_MODE].v = (uint8_t)nx;
		settings_apply(SET_MODE);
	}
	home_draw();			// the mode pill shows the new mode: no pop-up over the card
	vfo_clean_note(was);
	// 1.3.1 (video IMG_0029): just onto the VFO from a channel: how to get back (a press here steps the mode)
	if (entered && !was && radio_is_vfo() && !settings[SET_SK1L].v)
		toast(rf_is_air(rv.hz) ? "VFO. SK1 again: the channel" : "VFO. Hold SK1: the channel");
}

// ---- 1.1.2: sides A and B, as on the UV-32. * swaps them; each side keeps its own channel or VFO (frequency and
// mode). The side not in use shows in the small card on the home screen and is the one dual watch looks at.
// Kept in saved.x[140..150]: [140] 0xB1 when set, [141] 1 = VFO, [142] zone, [143..144] channel, [145..148] VFO Hz,
// [149] VFO mode, [150] 1 while B is in use
static void side_show_other(void)	// the other side's frequency and name to the home card and dual watch
{
	if (saved.x[140] != 0xB1) return;
	uint32_t hz; memcpy(&hz, &saved.x[145], 4);
	int z = saved.x[142], i = saved.x[143] | saved.x[144] << 8;
	if (!saved.x[141] && z < zone_count() && i < zone_len(z)) { const chan_t *c = zone_chan(z, i); radio_set_b(c->rx, c->name[0] ? c->name : "CHANNEL", c->am == 1); }
	else if (hz) radio_set_b(hz, "VFO", saved.x[149] == 10);
}
static void ab_swap(void)
{
	if (rv.scan) radio_scan(0);
	// what this side is on now
	uint8_t was_vfo = (uint8_t)radio_is_vfo(), was_z = (uint8_t)radio_zone(), was_mode = (uint8_t)settings[SET_MODE].v;
	int was_i = radio_index(); uint32_t was_hz = rv.hz;
	// the other side (first time: the dual watch channel, so B starts somewhere useful)
	int vfo, z, i, mode; uint32_t hz;
	if (saved.x[140] == 0xB1) { vfo = saved.x[141]; z = saved.x[142]; i = saved.x[143] | saved.x[144] << 8; memcpy(&hz, &saved.x[145], 4); mode = saved.x[149]; }
	else { vfo = 0; z = 0; i = saved.b_idx < 40 ? saved.b_idx : 11; hz = 0; mode = 0; }
	if (vfo || z >= zone_count() || i >= zone_len(z)) {
		if (!hz) hz = rv.hz;
		settings[SET_MODE].v = mode <= 10 ? mode : 0; settings_apply(SET_MODE);
		radio_vfo(hz);
	} else {
		radio_select(z, i);
	}
	saved.x[140] = 0xB1; saved.x[141] = was_vfo; saved.x[142] = was_z;
	saved.x[143] = (uint8_t)was_i; saved.x[144] = (uint8_t)(was_i >> 8); memcpy(&saved.x[145], &was_hz, 4); saved.x[149] = was_mode;
	saved.x[150] = side_b_now() ? 0 : 1;
	settings_dirty();
	side_show_other();
	home_draw();
	toast(side_b_now() ? "Side B" : "Side A");
}
// * on the home screen: a press swaps A and B (on release), a hold (0.8 s) is the monitor, as before
static int star_wait, star_fired;
static void star_tick(uint32_t ms)
{
	static uint32_t t;
	if (!star_wait) { t = 0; return; }
	if (screen != S_HOME) { star_wait = 0; return; }
	if (raw_key == K_STAR) {
		if (!star_fired && (t += ms) >= 800) { star_fired = 1; radio_monitor(!radio_monitoring()); home_pills(); }
		return;
	}
	star_wait = 0;
	if (!star_fired) ab_swap();
}

// ---- dual watch ----
// 1.3 (GitHub #30): the side watched is the home screen's other side (the one * swaps to: any channel of any zone, or
// a VFO frequency), where the app had a WaveX zone channel of its own. Up / Down step it through its zone, P1 / P2
// through the zones. Dual watch stays on over power-off (saved.x[136]).
static int dual_b = 11;		// WaveX zone index for the other side until one has been chosen (GMRS 1)
static void side_show_other(void);
static int zone_shown(int z);
static void other_get(int *vfo, int *z, int *i, uint32_t *hz)
{
	if (saved.x[140] == 0xB1) { *vfo = saved.x[141]; *z = saved.x[142]; *i = saved.x[143] | saved.x[144] << 8; memcpy(hz, &saved.x[145], 4); }
	else { *vfo = 0; *z = 0; *i = dual_b; *hz = 0; }
	if (!*vfo && (*z >= zone_count() || *i >= zone_len(*z))) { *z = 0; *i = dual_b; }	// (a zone or channel that has gone)
}
static void other_put(int vfo, int z, int i, uint32_t hz)
{
	if (saved.x[140] != 0xB1) { saved.x[149] = 0; saved.x[150] = 0; }	// the first other side: this side is A
	if (!vfo) hz = zone_chan(z, i)->rx;
	saved.x[140] = 0xB1; saved.x[141] = (uint8_t)(vfo != 0); saved.x[142] = (uint8_t)z;
	saved.x[143] = (uint8_t)i; saved.x[144] = (uint8_t)(i >> 8); memcpy(&saved.x[145], &hz, 4);
	if (!vfo && z == 0) { dual_b = i; saved.b_idx = (uint8_t)i; }
	settings_dirty();
	side_show_other();
}
static void dual_set(int on) { radio_dual(on); saved.x[136] = (uint8_t)(on != 0); settings_dirty(); }
static void dual_draw(void)
{
	char t[80], *p;
	int vfo, z, i; uint32_t hz;
	other_get(&vfo, &z, &i, &hz);
	int b = saved.x[150] == 1;		// this side is B (the other one is A)
	app_title("Dual watch");
	gfx_round(83, 54, 54, 54, 14, C_ORANGE, C_BG);
	gfx_icon(95, 66, icons[IC_DUAL], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_round(CARD_X, 116, CARD_W, 124, 14, C_CARD, C_BG);
	gfx_text(&f_small, 16, 122, b ? "SIDE B  (this side)" : "SIDE A  (this side)", C_DIM, C_CARD);
	p = put_s(t, rv.name); p = put_s(p, "  "); put_freq(p, rv.hz, 3);
	text_fit(&f_med, 16, 140, t, C_TEXT, C_CARD, 200);
	p = put_s(t, b ? "SIDE A  " : "SIDE B  "); put_s(p, vfo ? "VFO" : zone_name(z));
	text_fit(&f_small, 16, 174, t, C_TEAL, C_CARD, 200);
	if (vfo) { p = put_freq(t, hz, 4); put_s(p, " MHz"); }
	else { const chan_t *c = zone_chan(z, i); p = put_s(t, c->name); p = put_s(p, "  "); put_freq(p, c->rx, 3); }
	text_fit(&f_med, 16, 192, t, C_TEXT, C_CARD, 200);
	gfx_text_c(&f_med, SAFE_W / 2, 246, radio_dual_on() ? "Dual watch ON" : "Dual watch off", radio_dual_on() ? C_GREEN : C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 274, "OK: on / off   Up Down: its channel", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, "P1 P2: its zone   * at home: swap", C_DIM, C_BG);
}
static void dual_key(int k)
{
	int vfo, z, i; uint32_t hz;
	if (k == K_OK) { dual_set(!radio_dual_on()); return; }
	if (k != K_UP && k != K_DOWN && k != K_P1 && k != K_P2) return;
	other_get(&vfo, &z, &i, &hz);
	if (k == K_UP || k == K_DOWN) {
		if (vfo) {				// a VFO frequency: a step of the radio's step
			uint32_t st = step_hz[settings[SET_STEP].v];
			hz = k == K_UP ? hz + st : hz - st;
			if (hz < 16000000 || hz > rf_rx_max()) return;
		} else { int n = zone_len(z); if (n < 1) return; i = (i + (k == K_UP ? 1 : n - 1)) % n; }
	} else {					// the next zone that has channels (the zones the list shows)
		int zc = zone_count(), nz = vfo ? (k == K_P2 ? -1 : 0) : z;
		for (int n = 0; n < zc; n++) {
			nz = k == K_P2 ? (nz + 1) % zc : (nz + zc - 1) % zc;
			if (zone_shown(nz) && zone_len(nz) > 0) break;
		}
		if (nz < 0 || zone_len(nz) < 1) return;
		vfo = 0; z = nz; i = 0;
	}
	other_put(vfo, z, i, hz);
}

static int have_pos(void) { return gps.fix || saved.last_lat != 0x7FFFFFFF; }

// ---- repeaters: nearest first (GPS), OK listens with the offset and tone set ----
static void rpt_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ZONE_RPT, i);
	int n = 0;
	while (c->name[n] && c->name[n] != ' ' && n < 7) { a[n] = c->name[n]; n++; }	// the callsign
	a[n] = 0;
	char *p = put_freq(b, c->rx, 3);
	p = put_s(p, c->tx > c->rx ? "+ " : "- ");
	uint32_t mi10 = (uint32_t)radio_repeater_km10(i) * 621 / 1000;	// 0.1 mile
	if (have_pos()) { p = put_u(p, mi10 / 10, 1, ' '); put_s(p, "mi"); }
	else if (c->rx_tone && !(c->rx_tone & 0x8000)) put_fix(p, c->rx_tone, 1);
}
static void repeaters_open(void)
{
	if (gps.fix) radio_sort_repeaters(gps.lat_e5, gps.lon_e5);
	else if (saved.last_lat != 0x7FFFFFFF) radio_sort_repeaters(saved.last_lat, saved.last_lon);
	list_set(zone_len(ZONE_RPT), 0, rpt_row);
	lst_small = 1;
}
static void repeaters_draw(void)
{
	list_draw("Repeaters", "");
	if (!lst_n) {
		gfx_round(CARD_X, 60, CARD_W, 120, 14, C_CARD, C_BG);
		gfx_text_c(&f_med, SAFE_W / 2, 78, "No repeaters yet", C_TEXT, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 110, "Load the ones for your area", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 126, "from wavexradio.com/dm32", C_CYAN, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 142, "(My radio > Repeaters)", C_DIM, C_CARD);
	}
	if (lst_n) {			// the selected one's town and tone under the list
		const chan_t *c = zone_chan(ZONE_RPT, lst_i);
		char t[80], *p = put_s(t, c->name);
		if (c->rx_tone & 0x8000) { p = put_s(p, "  D"); uint16_t o = c->rx_tone & 0x1FF; *p++ = (char)('0' + (o >> 6 & 7)); *p++ = (char)('0' + (o >> 3 & 7)); *p++ = (char)('0' + (o & 7)); *p++ = c->rx_tone & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (c->rx_tone) { p = put_s(p, "  T"); put_fix(p, c->rx_tone, 1); }
		gfx_fill(0, 276, SAFE_W, 34, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 276, t, C_CYAN, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 292, gps.fix ? "Nearest first   OK: listen and talk" : have_pos() ? "From your last GPS position" : "No position yet: listed by area", C_DIM, C_BG);
	}
}

// ---- recent: every signal heard ----
static void recent_row(int i, char *a, char *b)
{
	const recent_t *r = &recent[i];
	int h = r->hour;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(a, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, r->minute, 2, '0'); *p++ = ' ';
	strncpy(p, r->name, 8); p[8] = 0;
	p = put_freq(b, r->hz, 3); p = put_s(p, " ");
	p = put_u(p, r->secs, 1, ' '); put_s(p, "s");
}
static void recent_draw(void) { list_draw("Recent", recent_n ? (recent[lst_i].src ? "OK: go there   #: call this ID" : "OK: go to that frequency") : ""); if (!recent_n) empty_card(IC_RECENT, C_ORANGE, "Nothing heard yet", "Signals the radio hears show here"); }

// ---- distance on the ground, flat-earth (fine for radio range): 0.1 miles ----
__attribute__((unused)) static uint32_t isqrt64(uint64_t v) { uint64_t r = 0, b = (uint64_t)1 << 62; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (uint32_t)r; }
static uint32_t miles10(int32_t la, int32_t lo)	// APRS+: on the great circle (geo.h), as the rest of the APRS LoRa+ project
{
	return (uint32_t)((uint64_t)geo_metres_e5(gps.lat_e5, gps.lon_e5, la, lo) * 10 / 1609);
}

// ---- APRS: stations heard, a station's card, messages, the map, Setup (APRS+: aprs_ui.inc) ----
#include "aprs_ui.inc"
#include "nav.inc"

// ---- pager: POCSAG and FLEX pages on a pager frequency ----
// 1.2: DAPNET's 439.9875 (amateur paging, Europe and beyond) and the frequency you were on (tune the VFO to your local
// pager frequency, then open the app), and your channel back when the app closes, as APRS does (Discord: where is the
// POCSAG frequency?)
// FLEX (1600 bps, 2-level) is decoded on all of them: 169.650 is the Dutch P2000
static const uint32_t pager_hz[] = { 152007500, 152240000, 157450000, 158100000, 163250000, 169650000, 439987500, 0 };
#define NPAGER ((int)(sizeof pager_hz / sizeof pager_hz[0]))
static int pager_i, pg_moved, pg_pv, pg_pz, pg_pi; static uint32_t pg_ph;
static uint32_t pager_freq(int i) { return pager_hz[i] ? pager_hz[i] : pg_ph ? pg_ph : pager_hz[0]; }
static void pager_restore(void)
{
	if (!pg_moved) return;
	pg_moved = 0;
	if (rf.hz != pager_freq(pager_i)) return;	// tuned elsewhere meanwhile: leave it there
	if (pg_pv) radio_vfo(pg_ph); else radio_select(pg_pz, pg_pi);
}
static int page_view = -1;
static void pfx_load(void)	// the capcode filter: 1.5: x[46..48] the digits as a number (24 bits), x[49] how many (0: none)
{
	uint32_t v = xbits(46, 0, 24); uint8_t n = saved.x[49];
	if (n > 7 || v > 9999999u) { n = 0; v = 0; }
	pager_pfx = v; pager_pfxn = n;
}
static void pfx_key(int k)	// 0-9 add a digit (an eighth starts over), * takes one off, # clears
{
	uint32_t v = pager_pfx; int n = pager_pfxn;
	if (k >= K_0 && k <= K_9) { if (n >= 7) { v = 0; n = 0; } v = v * 10 + (uint32_t)(k - K_0); n++; }
	else if (k == K_STAR) { if (n) { v /= 10; n--; } }
	else { v = 0; n = 0; }
	pager_pfx = v; pager_pfxn = (uint8_t)n;
	xbits_set(46, 0, 24, v); saved.x[49] = (uint8_t)n; settings_dirty();
}
static void pager_row(int i, char *a, char *b)
{
	const page_t *pg = &pages[i];
	char *p = put_u(a, pg->ric, 1, ' '); (void)p;
	if (pg->baud == 16) { strncpy(a, pg->text, 14); a[14] = 0; }		// FLEX (P2000): what it says, not the capcode
	int h = pg->hour; if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, pg->minute, 2, '0');
}
static void pager_draw(void)
{
	char t[80], *p;
	if (page_view >= 0 && page_view < npages) {
		const page_t *pg = &pages[page_view];
		app_title("Page");
		gfx_round(CARD_X, 52, CARD_W, 224, 14, C_CARD, C_BG);
		p = put_s(t, "RIC "); p = put_u(p, pg->ric, 1, ' '); p = put_s(p, pg->numeric ? "  numeric  " : "  text  "); p = put_u(p, (uint32_t)pg->baud * 100 + (pg->baud == 5 ? 12 : 0), 1, ' '); put_s(p, " bd");
		gfx_text(&f_small, 14, 60, t, C_DIM, C_CARD);
		int n = (int)strlen(pg->text), pitch = n <= 40 ? 30 : n <= 100 ? 21 : 17;	// the text, wrapped at words; long ones smaller
		const font_t *f = n <= 40 ? &f_med : n <= 100 ? &f_small : &f_tiny;
		const char *s = pg->text;
		for (int y = 90; *s && y + pitch <= 274; y += pitch) {
			int k = 0, sp = 0;
			for (; s[k] && k < 46; k++) {
				t[k] = s[k]; t[k + 1] = 0;
				if (gfx_text_w(f, t) > CARD_W - 20) break;
				if (s[k] == ' ') sp = k;
			}
			if (s[k] && s[k] != ' ' && sp) k = sp;		// not in the middle of a word
			if (!k) k = 1;
			t[k] = 0; gfx_text(f, 14, y, t, C_TEXT, C_CARD);
			s += k; while (*s == ' ') s++;
		}
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, "Back: the list", C_DIM, C_BG);
		return;
	}
	list_draw("Pager", "");
	if (!npages) empty_card(IC_PAGER, C_PURPLE, "Listening for pages", "POCSAG and FLEX pages show here");
	gfx_fill(0, 268, SAFE_W, 42, C_BG);
	p = put_freq(t, rv.hz, 4); p = put_s(p, pager_hz[pager_i] == 439987500 ? " DAPNET  syncs " : pager_hz[pager_i] == 169650000 ? " FLEX   syncs " : !pager_hz[pager_i] ? " yours  syncs " : " MHz   syncs "); put_u(p, pager_hz[pager_i] == 169650000 ? flex_syncs : pocsag_syncs, 1, ' ');
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, t, C_CYAN, C_BG);
	if (pager_pfxn) {	// the capcode filter: the digits typed, the rest as x
		p = put_s(t, "Capcode ");
		uint32_t d = 1; for (int i = 1; i < pager_pfxn; i++) d *= 10;
		for (int i = 0; i < 7; i++) { if (i < pager_pfxn) { *p++ = (char)('0' + pager_pfx / d % 10); d = d > 1 ? d / 10 : 1; } else *p++ = 'x'; }
		*p = 0;
		put_s(p, "   *: del  #: all");
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, t, C_ORANGE, C_BG);
	} else gfx_text_c(&f_tiny, SAFE_W / 2, 288, "P1/P2 channel  OK read  0-9 filter", C_DIM, C_BG);
}
static void pager_open(void)
{
	page_view = -1; pfx_load();
	if (!pg_moved) { pg_moved = 1; pg_pv = radio_is_vfo(); pg_pz = radio_zone(); pg_pi = radio_index(); pg_ph = rv.hz; }
	radio_vfo(pager_freq(pager_i));
	radio_decoders(DEC_PAGER);
	list_set(npages, 0, pager_row);
}

// ---- satellites: next passes, live look angles, Doppler-corrected tuning ----
static double jd_now(void)
{
	return jd_of(2000 + gps.year, gps.month, gps.day, gps.hour, gps.minute, gps.second);
}
static double obs_lat(void) { return gps.fix ? gps.lat_e5 / 1e5 : saved.last_lat / 1e5; }
static double obs_lon(void) { return gps.fix ? gps.lon_e5 / 1e5 : saved.last_lon / 1e5; }
static char *put_local(char *p, double jd)	// a time as local h:mm
{
	double utc_min = (jd + 0.5 - (double)(long long)(jd + 0.5)) * 1440.0;
	int z = settings[SET_TZ].v;
	int m = (int)(utc_min + 0.5) + (z < NTZ ? tz_off(z) : 0) + lt_dst * 60;
	m = ((m % 1440) + 1440) % 1440;
	int h = m / 60;
	if (!settings[SET_HOURS].v) h = h % 12 ? h % 12 : 12;
	p = put_u(p, (uint32_t)h, 1, ' '); *p++ = ':';
	return put_u(p, (uint32_t)(m % 60), 2, '0');
}
#include "sat_ui.inc"

// ---- contacts: your DMR ID, then the talkgroups (OK calls one on the VFO in DMR) ----
static int id_edit;
static uint32_t id_val;
// Contacts: your IDs first (DMR / P25 ID, NXDN ID, NXDN talk group, NXDN RAN), then the talk groups
#define C_IDS 9
static const char *const id_title[C_IDS] = { "My DMR ID", "My NXDN ID", "NXDN talk group", "NXDN RAN", "My MDC ID", "Emergency calls", "DMR privacy", "Privacy key", "Encrypt my TX" };
static const char *const id_help[C_IDS] = { "Your 7-digit ID (radioid.net); P25 too", "1 to 65519", "1 to 65519", "0 to 63", "1 to 65535 (sent as 4 hex digits)", "", "", "Basic: 1-255. 16-bit: 0-65535. Others: key ID", "" };
static const uint32_t id_max[C_IDS] = { 16777215u, 65519u, 65519u, 63u, 65535u, 1u, 0, 65535u, 1u };
// DMR privacy (crypt.h) in saved.x: [64] type, [65..66] basic key, [67] key ID, [68..99] key (the PC page), [100] encrypt TX
void ui_crypt_apply(void)
{
	crypt_set(saved.x[64], (uint16_t)(saved.x[65] << 8 | saved.x[66]), saved.x[67], &saved.x[68], saved.x[100]);
}
void ui_reapply(void) { analog_apply(); ui_crypt_apply(); }
static int key_present(void) { for (int i = 0; i < 32; i++) if (saved.x[68 + i]) return 1; return 0; }
static uint32_t id_get(int k)
{
	switch (k) {
	case 0: return radio_dmr_id();
	case 1: return saved.nxdn_id ? saved.nxdn_id : 1;
	case 2: return saved.nxdn_tg ? saved.nxdn_tg : 1;
	case 3: return saved.nxdn_ran ? saved.nxdn_ran : 1;
	default: { uint32_t m = (uint32_t)(saved.x[0] << 8 | saved.x[1]); return m ? m : 1; }
	}
}
static void contact_row(int i, char *a, char *b)
{
	if (i == 5) { put_s(a, id_title[i]); put_s(b, dmr_emergency ? "ON" : "Off"); return; }
	if (i == 6) { put_s(a, id_title[i]); put_s(b, priv_names[crypt_type()]); return; }
	if (i == 7) {
		int t = crypt_type(); put_s(a, t == PRIV_BASIC || t == PRIV_ANYTONE ? "Privacy key" : "Key ID");
		if (t == PRIV_OFF) put_s(b, "-");
		else if (t == PRIV_BASIC || t == PRIV_ANYTONE) put_u(b, (uint32_t)(saved.x[65] << 8 | saved.x[66]), 1, ' ');
		else { char *p = put_u(b, saved.x[67], 1, ' '); put_s(p, key_present() ? "  key set" : "  no key (PC page)"); }
		return;
	}
	if (i == 8) { put_s(a, id_title[i]); put_s(b, crypt_tx_on() ? "ON" : "Off"); return; }
	if (i < C_IDS) {
		put_s(a, id_title[i]);
		if (i == 0 && !radio_dmr_id()) put_s(b, "not set"); else put_u(b, id_get(i), 1, ' ');
		return;
	}
	put_u(a, tgs[i - C_IDS].id, 1, ' ');
	put_s(b, tgs[i - C_IDS].name);
}
static void contacts_draw(void)
{
	if (id_edit) {
		char t[80];
		app_title(id_title[id_edit - 1]);
		gfx_round(CARD_X, 80, CARD_W, 60, 14, C_CARD, C_BG);
		if (id_val) put_u(t, id_val, 1, ' '); else put_s(t, "-");
		gfx_text_c(&f_big, SAFE_W / 2, 94, t, C_TEXT, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 160, id_help[id_edit - 1], C_DIM, C_BG);
		gfx_text_c(&f_small, SAFE_W / 2, 184, "Back: delete    OK: save", C_DIM, C_BG);
		return;
	}
	list_draw("Contacts", "OK: call it on the VFO (DMR)");
}

// 1.2.1: the standard DCS code in a 23-bit word the chip read off the air (0x69 / 0x6A), which can sit at any
// rotation and either way up, as the stock firmware's code search takes it. An inverted code is also some other
// code the right way up (D023I = D047N): "own", the channel's code, is tried first so the answer is in its terms.
// Returns the code (octal digits as a number, 0 none), *inv = inverted
static int dcs_decode(uint32_t w, int own, int *inv)
{
	for (int pass = own ? 0 : 1; pass < 2; pass++)
		for (int pol = 0; pol < 2; pol++, w ^= 0x7FFFFF)
			for (int r = 0; r < 23; r++, w = (w >> 1) | ((w & 1) << 22))
				if (((w >> 9) & 7) == 4 && (pass || (int)(w & 0x1FF) == own)) {
					uint32_t data = w & 0xFFF, rem = data << 11;
					for (int b = 22; b >= 11; b--) if (rem & (1u << b)) rem ^= 0xC75u << (b - 11);
					if ((rem << 12 | data) != w) continue;
					for (int i = 0; i < 104; i++) if (dcs_codes[i] == (w & 0x1FF)) { *inv = pol; return (int)dcs_codes[i]; }
				}
	return 0;
}
// ---- tools > radio check: what the chips report, for photos ----
static void radiochk_draw(int full)
{
	char t[96], *p;		// 1.3: 32 was too short for several of these lines (the last one with "Stack", a weak signal, big cable counts)
	if (full) { app_title("Radio check"); gfx_round(CARD_X, 48, CARD_W, 262, 14, C_CARD, C_BG); }
	// issue #74: the lines are gathered and the card's inside is drawn once (gfx_text_panel): no clear, no blink each second
	gfx_item_t it[12]; char bf[12][96]; int ni = 0;
#define RC_ADD(f_, x_, y_, s_, c_) do { strncpy(bf[ni], s_, 95); bf[ni][95] = 0; it[ni] = (gfx_item_t){ f_, (int16_t)(x_), (int16_t)(y_), c_, bf[ni] }; ni++; } while (0)
#define RC_FIT(f_, x_, y_, s_, c_, r_) do { fit_item(&it[ni], bf[ni], f_, x_, y_, s_, c_, r_); ni++; } while (0)
	int y = 52;
	p = put_s(t, "RF section ");
	put_s(p, rf.section == 'A' ? "A  FD6818" : rf.section == 'B' ? "B  FD6818B" : "- (no lock: no TX)");
	if (rf.chip_id && rf.chip_id != 0x4819 && rf.chip_id != 0x4829) {	// an ID neither chip gives: shown for a report
		static const char hx[] = "0123456789ABCDEF"; char *q = t + strlen(t);
		q = put_s(q, "  ID "); for (int k = 12; k >= 0; k -= 4) *q++ = hx[(rf.chip_id >> k) & 15]; *q = 0;
	}
	RC_ADD(&f_small, 16, y, t, rf.section == '-' ? C_RED : C_TEXT); y += 24;
	p = put_s(t, "Signal "); p = put_s(p, rf.dbm < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.dbm < 0 ? -rf.dbm : rf.dbm), 1, ' ');
	p = put_s(p, "  quiet "); p = put_s(p, rf.quiet < 0 ? "-" : ""); p = put_u(p, (uint32_t)(rf.quiet < 0 ? -rf.quiet : rf.quiet), 1, ' ');	// 1.1.3
	p = put_s(p, "  raw "); put_u(p, rf.rssi_raw, 1, ' ');
	RC_FIT(&f_small, 16, y, t, C_TEXT, 206); y += 24;
	static const char hx[] = "0123456789ABCDEF";
	if (radio_tone() && !rv.am) {		// 1.2.1: a receive tone or code: the chip's status word, and of the looks with a
		// carrier since the channel was tuned, how many had "found" (F) and the other station's "tail" (T)
		p = put_s(t, "Nz "); p = put_u(p, rf.noise, 1, ' '); p = put_s(p, rf.open ? " open " : " shut ");
		for (int k = 12; k >= 0; k -= 4) *p++ = hx[(rf.sub >> k) & 15];
		p = put_s(p, " F"); p = put_u(p, rf.sub_found, 1, ' '); *p++ = '/'; p = put_u(p, rf.sub_n, 1, ' ');
		p = put_s(p, " T"); p = put_u(p, rf.sub_tail, 1, ' '); *p = 0;
	} else { p = put_s(t, "Noise "); p = put_u(p, rf.noise, 1, ' '); p = put_s(p, rf.open ? "  open" : "  closed"); }
	{ int sm = radio_tone() && !rv.am;	// (the longer line in the small type)
	  RC_FIT(sm ? &f_tiny : &f_small, sm ? 10 : 16, y + (sm ? 3 : 0), t, rf.open ? C_GREEN : C_TEXT, 214); y += 24; }
	uint32_t id = flash_id();
	p = put_s(t, "Flash ");
	for (int i = 20; i >= 0; i -= 4) *p++ = hx[(id >> i) & 15];
	p = put_s(p, "  IDs "); p = put_u(p, iddb_count(), 1, ' ');	// the DMR ID database
	*p = 0;
	RC_ADD(&f_small, 16, y, t, id ? C_TEXT : C_RED); y += 24;
	p = put_s(t, "Z"); p = put_u(p, (uint32_t)codeplug_found(), 1, ' ');
	if (cal_page()) { static const char hx[] = "0123456789ABCDEF"; p = put_s(p, " Cal "); for (int i = 16; i >= 0; i -= 4) *p++ = hx[(cal_page() >> i) & 15]; p = put_s(p, " rx"); p = put_u(p, cal_rx_adjust(), 1, ' '); *p++ = '/'; put_u(p, cal_tx_center() + 384u, 1, ' '); }	// 1.1.2: stored / old guess
	else put_s(p, "  Cal: none");
	RC_FIT(&f_small, 16, y, t, cal_page() ? C_TEXT : C_RED, 206); y += 24;
	if (radio_tone() && !rv.am && !rv.tx) {	// 1.2.1: with a receive tone or code, what the chip measures on the
		// signal: the tone's frequency word (0x68, bit 15 = none) and the code word it reads (0x69 high, 0x6A low; bit 15 of 0x69 = none)
		uint16_t v[3] = { rf_reg(0x68), rf_reg(0x69), rf_reg(0x6A) };
		p = t;
		for (int i = 0; i < 3; i++) { *p++ = "89A"[i]; *p++ = ' '; for (int k = 12; k >= 0; k -= 4) *p++ = hx[(v[i] >> k) & 15]; *p++ = ' '; }
		int inv = 0, c = v[1] & 0x8000 ? 0 : dcs_decode(((uint32_t)(v[1] & 0x7FF) << 12) | (v[2] & 0xFFF), radio_tone() & 0x8000 ? radio_tone() & 0x1FF : 0, &inv);
		if (c) { *p++ = 'D'; *p++ = (char)('0' + (c >> 6)); *p++ = (char)('0' + ((c >> 3) & 7)); *p++ = (char)('0' + (c & 7)); *p++ = inv ? 'I' : 'N'; }
		else if (!(v[0] & 0x8000)) { uint32_t hz10 = ((uint32_t)(v[0] & 0x1FFF) * 4843u + 5000u) / 10000u; p = put_u(p, hz10 / 10, 1, ' '); *p++ = '.'; *p++ = (char)('0' + hz10 % 10); p = put_s(p, "Hz"); }
		*p = 0;
	} else {
		p = put_s(t, "PA L/M/H "); p = put_u(p, cal_drive(rf.hz, 0), 1, ' '); *p++ = '/'; p = put_u(p, cal_drive(rf.hz, 1), 1, ' '); *p++ = '/';
		put_u(p, cal_drive(rf.hz, 2), 1, ' ');
	}
	RC_ADD(&f_tiny, 16, y + 2, t, C_TEXT); y += 20;
	p = put_s(t, "FM ");
	p = put_s(p, fm_chip < 0 ? "-" : fm_chip ? "ok" : "none");
	p = put_s(p, "  Cable "); p = put_u(p, port_rx_count(), 1, ' ');	// 1.1.1: bytes heard on the cable
	p = put_s(p, " ok"); p = put_u(p, port_frames_ok(), 1, ' ');	// 1.1.2: PC frames taken, and errors (bad checksums,
	if (port_errors()) { p = put_s(p, " err"); p = put_u(p, port_errors(), 1, ' '); }	// overruns, framing, breaks)
	if (board_uart_div != 45) { p = put_s(p, " "); p = put_u(p, board_sys_mhz, 1, ' '); p = put_s(p, "/"); p = put_u(p, board_uart_div, 1, ' '); }	// the clock / divisor, when odd
	*p = 0;
	RC_FIT(&f_small, 16, y, t, fm_chip == 0 ? C_RED : board_uart_div != 45 || port_errors() ? C_ORANGE : C_TEXT, 206); y += 24;
	if (rv.mode == 2 && dsp_load) {		// EA7JRS: P25: the DSP time by part (demodulator, codes, vocoder)
		p = put_s(t, "DSP "); p = put_u(p, dsp_load, 1, ' '); p = put_s(p, "%  dem "); p = put_u(p, p25_load[0], 1, ' ');
		p = put_s(p, " fec "); p = put_u(p, p25_load[1], 1, ' '); p = put_s(p, " voc "); put_u(p, p25_load[2], 1, ' ');
	} else {
		p = put_s(t, "Battery ADC "); p = put_u(p, (uint32_t)(rv.battery_raw < 0 ? 0 : rv.battery_raw), 1, ' ');
		p = put_s(p, "  DSP "); p = put_u(p, dsp_load, 1, ' '); put_s(p, "%  ");
	}
	RC_ADD(&f_small, 16, y, t, C_TEXT); y += 24;
	p = put_s(t, "Freq "); p = put_freq(p, rf.hz, 4); p = put_s(p, "  no-lock "); put_u(p, rf.pll_fail, 1, ' ');
	RC_ADD(&f_small, 16, y, t, C_TEXT); y += 24;
	{ char ct[80]; p = put_s(ct, "Codec: "); strncpy(p, codec_status(), 50); p[50] = 0;
	  RC_FIT(&f_tiny, 16, y + 2, ct, codec_ready() ? C_GREEN : C_ORANGE, 206); }
	uint32_t ns; int st = settings_state(&ns);
	p = put_s(t, "Settings: ");
	if (crash_log.magic == CRASH_MAGIC && crash_log.count) {	// 1.1: the last crash, for a report
		static const char hx[] = "0123456789ABCDEF";
		p = put_s(t, "Crash "); p = put_u(p, crash_log.count, 1, ' '); p = put_s(p, "x  v"); p = put_u(p, crash_log.vec, 1, ' '); p = put_s(p, " at ");
		for (int i = 28; i >= 0; i -= 4) *p++ = hx[(crash_log.pc >> i) & 15];
		*p = 0; st = 0;
	} else if (st < 0) put_s(p, "loaded, none saved yet");
	else { p = put_s(p, st ? "saved OK (" : "SAVE FAILED ("); p = put_u(p, ns, 1, ' '); p = put_s(p, ")"); }
	if (!(crash_log.magic == CRASH_MAGIC && crash_log.count) && board_stack_free()) {	// 1.3: the spare stack, for a report
		p = t + strlen(t); p = put_s(p, "  Stack "); p = put_u(p, board_stack_free() / 1024, 1, ' '); *p++ = '.'; p = put_u(p, board_stack_free() % 1024 * 10 / 1024, 1, '0'); put_s(p, "k");
	}
	RC_ADD(&f_tiny, 16, y + 22, t, st == 0 ? C_RED : C_DIM);
	gfx_text_panel(10, 52, 204, y + 22 + f_tiny.h - 52, C_CARD, it, ni);
#undef RC_ADD
#undef RC_FIT
}

// ---- tools > DMR check (1.3 test5): what this radio's DMR modem received and sent, for photos. Radios side by side,
// one keys up, and each screen says what it sent or what it made of it. The "this over" counts start again when
// bursts come after 1.5 s without any, and at each key-up; the last lines count from power-on. Keys: 5 which color
// codes are received (kept), 9 the newer RF section's receive set-up (kept; dmr.c at dmr_bset), 1 / 3 the modem's AF
// gain and 7 its receive polarity (bench tests: until the next tune) ----
typedef struct { uint32_t def, use, voice, lc, term, fec; } dck_rx_t;
typedef struct { uint32_t tick, sent, rf, pa; } dck_tx_t;
static dck_rx_t dck_rx0, dck_rxp;
static dck_tx_t dck_tx0;
static uint32_t dck_quiet = 60000, dck_acc;
static uint8_t dck_was_tx;
static void dck_rx_now(dck_rx_t *r) { r->def = dmr_diag.deframes; r->use = dmr_diag.usable; r->voice = dmr_stats.bursts; r->lc = dmr_stats.lcs; r->term = dmr_stats.terms; r->fec = dmr_stats.bad_frames; }
static void dck_tx_now(dck_tx_t *t) { t->tick = dmr_diag.tx_ticks; t->sent = dmr_stats.tx_bursts; t->rf = dmr_rftx_n; t->pa = rf.pa_keys; }
static void dmrchk_track(uint32_t ms)	// every UI tick, the screen open or not: an over is counted from its start
{
	dck_rx_t n; dck_rx_now(&n);
	if (n.def != dck_rxp.def) { if (dck_quiet >= 1500) dck_rx0 = dck_rxp; dck_quiet = 0; }
	else if (dck_quiet < 60000) dck_quiet += ms;
	dck_rxp = n;
	if (rv.tx && !dck_was_tx) dck_tx_now(&dck_tx0);
	dck_was_tx = rv.tx;
}
static char *put_phase(char *p, uint32_t ph)	// PHASE_OUT: the AF phase's largest (b29:16) and smallest (b13:0), 14 bits signed
{
	int hi = (int)((ph >> 16) & 0x3FFF), lo = (int)(ph & 0x3FFF);
	if (hi & 0x2000) hi -= 0x4000;
	if (lo & 0x2000) lo -= 0x4000;
	*p++ = hi < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(hi < 0 ? -hi : hi), 1, ' ');
	*p++ = ' '; *p++ = lo < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(lo < 0 ? -lo : lo), 1, ' ');
	return p;
}
static char *put_hex(char *p, uint32_t v, int digits) { static const char hx[] = "0123456789ABCDEF"; for (int i = 4 * (digits - 1); i >= 0; i -= 4) *p++ = hx[(v >> i) & 15]; *p = 0; return p; }
static void dck_line(int *y, const char *t, color_t c, int tiny)
{
	gfx_item_t it; char b[64];		// the line and its background in one go (issue #74)
	if (tiny || 16 + gfx_text_w(&f_small, t) > 210) fit_item(&it, b, &f_tiny, 12, *y + (tiny ? 1 : 3), t, c, 212);
	else fit_item(&it, b, &f_small, 16, *y, t, c, 999);
	gfx_text_panel(8, *y, 204, tiny ? 18 : 22, C_CARD, &it, 1);
	*y += tiny ? 19 : 23;
}
static void dmrchk_draw(int full)
{
	char t[96], *p;
	if (full) { app_title("DMR check"); gfx_round(CARD_X, 48, CARD_W, 262, 14, C_CARD, C_BG); }
	int y = 52, on = dmr_active();
	dck_rx_t r; dck_tx_t x; dck_rx_now(&r); dck_tx_now(&x);
	p = put_s(t, "RF "); *p++ = rf.section; *p = 0;
	if (on) {
		p = put_s(p, "  CC"); p = put_u(p, rv.cc, 1, ' '); p = put_s(p, " TS"); p = put_u(p, rv.ts, 1, ' ');
		p = put_s(p, dmr_diag.any ? "  any CC" : "  CC match"); if (!dmr_cc_mode) put_s(p, " (auto)");
	} else put_s(p, "  not on DMR (SK1 sets it)");
	dck_line(&y, t, on ? C_TEXT : C_ORANGE, 0);
	uint32_t def = r.def - dck_rx0.def, use = r.use - dck_rx0.use;
	p = put_s(t, "RX slots "); p = put_u(p, def, 1, ' '); p = put_s(p, "  good "); put_u(p, use, 1, ' ');
	dck_line(&y, t, use ? C_GREEN : def ? C_RED : C_TEXT, 0);
	p = put_s(t, "voice "); p = put_u(p, r.voice - dck_rx0.voice, 1, ' '); p = put_s(p, "  LC "); p = put_u(p, r.lc - dck_rx0.lc, 1, ' ');
	p = put_s(p, "  end "); p = put_u(p, r.term - dck_rx0.term, 1, ' '); p = put_s(p, "  fec "); put_u(p, r.fec - dck_rx0.fec, 1, ' ');
	dck_line(&y, t, C_TEXT, 0);
	p = put_s(t, "from "); p = put_u(p, dmr_call.src, 1, ' '); p = put_s(p, dmr_call.group ? " > TG " : " > ID "); p = put_u(p, dmr_call.dst, 1, ' ');
	p = put_s(p, "  cc"); put_u(p, dmr_call.cc, 1, ' ');
	dck_line(&y, t, dmr_call.active ? C_GREEN : C_DIM, 0);
	p = put_s(t, "AF burst "); p = put_phase(p, dmr_diag.phase); p = put_s(p, "  bad "); p = put_phase(p, dmr_diag.phase_bad); *p = 0;
	dck_line(&y, t, C_TEXT, 1);
	{ uint32_t m = c7_rf_mode();
	  p = put_s(t, "AF now "); p = put_phase(p, on ? dmr_phase_now() : 0); p = put_s(p, " g"); p = put_hex(p, (m >> 16) & 0xFF, 2);
	  // the newer RF section: its receive set-up (1..4; a: finding one, k: the one kept or chosen) and the level now
	  if (on && dmr_diag.bset) { p = put_s(p, " s"); *p++ = (char)('0' + dmr_diag.bset); *p++ = dmr_bset ? 'k' : 'a'; *p = 0; }
	  if (on && dmr_diag.bset) { int l = dmr_diag.lvl; *p++ = ' '; if (l < 0) { *p++ = '-'; l = -l; } p = put_u(p, (uint32_t)l, 1, ' '); *p = 0; } }
	dck_line(&y, t, C_TEXT, 1);
	// the chip's own words for the last usable burst and the last unusable slot (RX_TYPE_INFO), and its error counts for
	// the last usable burst (RECV_INFO_COUNT: wrong sync symbols / FSK error)
	p = put_hex(t, dmr_diag.info, 8); *p++ = ' '; p = put_hex(p, dmr_diag.info_bad, 8); p = put_s(p, " err "); p = put_u(p, dmr_diag.err >> 24, 1, ' '); *p++ = '/'; put_u(p, dmr_diag.err & 0xFF, 1, ' ');
	dck_line(&y, t, C_TEXT, 1);
	uint32_t sent = x.sent - dck_tx0.sent, rfn = x.rf - dck_tx0.rf, pa = x.pa - dck_tx0.pa, tk = x.tick - dck_tx0.tick;
	p = put_s(t, "TX slots "); p = put_u(p, tk, 1, ' '); p = put_s(p, "  sent "); put_u(p, sent, 1, ' ');
	dck_line(&y, t, rv.tx && !tk ? C_RED : rv.tx ? C_ORANGE : C_TEXT, 0);
	p = put_s(t, "rf "); p = put_u(p, rfn, 1, ' '); p = put_s(p, "  pa "); p = put_u(p, pa, 1, ' '); p = put_s(p, "  no-lock "); put_u(p, rf.pll_fail, 1, ' ');
	dck_line(&y, t, sent && (!rfn || !pa) ? C_RED : C_TEXT, 0);
	p = put_s(t, "rst "); p = put_u(p, dmr_stats.restarts, 1, ' '); p = put_s(p, " stall "); p = put_u(p, dmr_diag.stalls, 1, ' ');
	p = put_s(p, " lost "); p = put_u(p, dmr_diag.stuck, 1, ' '); p = put_s(p, " stale "); p = put_u(p, dmr_diag.stale, 1, ' ');
	// (the newer RF section: strong signals that gave nothing for 0.8 s / set-ups changed for it)
	if (dmr_diag.bset) { p = put_s(p, " ns "); p = put_u(p, dmr_diag.nosync, 1, ' '); *p++ = '/'; put_u(p, dmr_diag.moves, 1, ' '); }
	dck_line(&y, t, dmr_diag.stalls || dmr_diag.stuck ? C_ORANGE : C_TEXT, 1);
	p = put_s(t, "ints "); p = put_u(p, dmr_diag.sys_ints, 1, ' '); p = put_s(p, " slots "); p = put_u(p, dmr_diag.ticks, 1, ' '); p = put_s(p, " m "); put_hex(p, c7_rf_mode(), 8);
	dck_line(&y, t, C_TEXT, 1);
	if (full) gfx_text_c(&f_tiny, SAFE_W / 2, 291, "5 CC 1/3 gain 7 pol 9 set OK clr", C_DIM, C_CARD);
}
static void dmrchk_key(int k)
{
	static const char *const mode[3] = { "Color code: by radio type", "Only the channel's color code", "Any color code" };
	if (k == K_OK) { dck_rx_now(&dck_rx0); dck_tx_now(&dck_tx0); dmrchk_draw(0); return; }
	if (k == K_5) { int m = (radio_dmr_cc_mode(-1) + 1) % 3; radio_dmr_cc_mode(m); dmrchk_draw(0); toast(mode[m]); return; }
	if (!dmr_active() || rv.tx) return;
	if (k == K_1 || k == K_3) {
		int g = (int)((c7_rf_mode() >> 16) & 0xFF) + (k == K_3 ? 2 : -2);
		c7_rf_mode_gain(g < 0x08 ? 0x08 : g > 0x7E ? 0x7E : g);
	} else if (k == K_7) c7_rf_mode_flip();
	else if (k == K_9) {		// the newer RF section's receive set-up: auto, 1, 2, 3, 4 (kept)
		static const char *const bs[5] = { "Set-up: auto (stock firmware's)", "Set-up 1: stock firmware's", "Set-up 2: stock, AFC off", "Set-up 3: raw audio, AFC off", "Set-up 4: raw audio (test5)" };
		if (rf.section != 'B') { toast("Only on the newer radios (RF B)"); return; }
		int b = (radio_dmr_bset(-1) + 1) % 5; radio_dmr_bset(b); dmrchk_draw(0); toast(bs[b]); return;
	}
	else return;
	dmrchk_draw(0);
}

#include "wx11.inc"
#include "gw.inc"		// APRS+: Reflectors, the gateways of hotspots and repeaters (Copyright (C) 2026 Manuel - EA7JRS)
#include "ssdv.h"
#include "ssdv.inc"		// APRS+: SSDV pictures in FSK (Copyright (C) 2026 Manuel - EA7JRS)

// ---- SSTV. The picture (sstv.c) is drawn line by line as it comes, 220 x 176 below the title; it isn't kept
// in RAM (there is no room), so it stays only while this app is open. Its frequency is kept in saved.x[60..63]
// (u32 Hz, 0: the default 145.800, the ISS). Digits type another one ("4340" or "434*0" = 434.000), OK keeps it.
// 1.5: # opens the send page (sstvtx.inc): a picture sent on this frequency
#define SSTV_Y 52
static char sstv_buf[12]; static int sstv_typing, sstv_fresh;
static uint8_t sx_on;			// 1.5: the send page is up (sstvtx.inc)
static void sx_open(void); static int sx_key(int k); static void sx_draw(int full);
static uint32_t sstv_hz(void)
{
	uint32_t v; memcpy(&v, &saved.x[60], 4);
	return v >= 16000000 && v <= rf_rx_max() ? v : 145800000u;
}
void sstv_row(const uint16_t *px, int y0, int y1)	// (sstv.c) rows of the picture, straight to the panel
{
	if (y0 >= 0 && y1 <= SSTV_H) net_sstv_row(px, y0, y1);	// the computer's page too (Network on the cable)
	if (screen != S_APP || app_id != A_SSTV || sx_on || y0 < 0 || y1 > SSTV_H) return;
	disp_window(SAFE_X, SAFE_Y + SSTV_Y + y0, SSTV_W, y1 - y0);
	for (int y = y0; y < y1; y++) disp_push(px, SSTV_W);
}
static void sstv_status(void)		// below the picture: the mode and progress, the frequency or the typing
{
	char t[80], *p;
	if (sx_on) return;			// (1.5: the send page has that place)
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, 277 - SSTV_Y - SSTV_H, C_BG);
	if (sstv_typing) {
		p = put_s(t, sstv_buf); put_s(p, "_ MHz");
		gfx_text_c(&f_med, SAFE_W / 2, 236, t, C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, "*: point  OK: keep  Back: erase", C_DIM, C_BG);
		return;
	}
	if (sstv_busy()) { p = put_s(t, sstv_mode()); p = put_s(p, "  "); p = put_u(p, (uint32_t)sstv_pct(), 1, ' '); put_s(p, "%"); }
	else if (sstv_mode()[0]) { p = put_s(t, sstv_mode()); p = put_s(p, "  pictures "); put_u(p, sstv_count(), 1, ' '); }
	else put_s(t, "Waiting for a picture");
	gfx_text_c(&f_small, SAFE_W / 2, 236, t, sstv_busy() ? C_GREEN : C_TEXT, C_BG);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz   0-9: frequency");
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, t, C_DIM, C_BG);
}
static void sstv_draw(void)
{
	if (sx_on) { sx_draw(0); return; }	// 1.5
	if (sstv_fresh) {			// on opening: the whole page (the picture area too)
		sstv_fresh = 0;
		app_title("SSTV");
		gfx_fill(0, SSTV_Y, SSTV_W, SSTV_H, RGB(0, 0, 0));
		gfx_text_c(&f_small, SAFE_W / 2, SSTV_Y + 70, "The picture shows here", C_DIM, RGB(0, 0, 0));
		gfx_text_c(&f_tiny, SAFE_W / 2, SSTV_Y + 96, "Martin, Scottie, PD, Robot, SC2, B&W", C_DIM, RGB(0, 0, 0));
	} else {				// later (a toast gone): all but the picture
		gfx_fill(0, 0, SAFE_W, SSTV_Y, C_BG); status_bar();
		gfx_text_c(&f_big, SAFE_W / 2, 19, "SSTV", C_TEXT, C_BG);
		gfx_fill(0, 277, SAFE_W, SAFE_H - 277, C_BG);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 282, "#: send a picture", C_DIM, C_BG);	// 1.5
	sstv_status();
}
static void sstv_open(void)
{
	sstv_typing = 0; sstv_fresh = 1; sx_on = 0;
	vfo_clean();
	radio_vfo(sstv_hz());
	radio_force_fm(1);			// (EA7JRS: FM whatever the VFO's mode, no dual watch or scan)
	sstv_reset();
	radio_decoders(DEC_SSTV);
}
static int sstv_key(int k)		// 1: the key was taken (the typed frequency)
{
	int n = (int)strlen(sstv_buf);
	if (sx_on) return sx_key(k);		// 1.5: the send page
	if (!sstv_typing) {
		if (k == K_HASH) { sx_open(); return 1; }	// 1.5
		if (k < K_0 || k > K_9) return 0;
		sstv_typing = 1; sstv_buf[0] = 0; n = 0;
	}
	if (k >= K_0 && k <= K_9) { if (n < 10) { sstv_buf[n] = (char)('0' + k - K_0); sstv_buf[n + 1] = 0; } }
	else if (k == K_STAR) { int dot = 0; for (int i = 0; i < n; i++) dot |= sstv_buf[i] == '.'; if (!dot && n && n < 10) { sstv_buf[n] = '.'; sstv_buf[n + 1] = 0; } }
	else if (k == K_BACK) { if (n) sstv_buf[n - 1] = 0; else sstv_typing = 0; }
	else if (k == K_OK) {
		uint32_t hz = n ? ed_parse_mhz(sstv_buf) : 0;
		if (n && (hz < 16000000 || hz > rf_rx_max())) { toast("Out of the radio's range"); return 1; }
		sstv_typing = 0;
		memcpy(&saved.x[60], &hz, 4); settings_dirty();
		vfo_clean();
		radio_vfo(sstv_hz());
		sstv_status();
		toast(n ? "Frequency kept" : "Back to 145.800");
		return 1;
	}
	else return 1;
	sstv_status();
	return 1;
}
#include "sstvtx.inc"		// 1.5: the send page

static void app_draw(void)
{
	switch (app_id) {
	case A_GPS: gps_draw(); return;
	case A_CLOCK: clock_draw(); return;
	case A_TOOLS: tools_draw(); return;
	case A_RSSI: graph_draw(1); return;
	case A_TONE: tone_draw(1); return;
	case A_MORSE: morse_draw(1); return;
	case A_REF: ref_draw(); return;
	case A_CB: cb_draw(); return;
	case A_CLONE: clone_draw(); return;
	case A_SMETER: smeter_draw(1); return;
	case A_WAYPT: waypt_draw(1); return;
	case A_DTMF: dtmf_draw(1); return;
	case A_WIRESX: wiresx_draw(1); return;
	case A_GW: gw_open(); return;
	case A_SSDV: ssdv_open(); return;
	case A_NET: net_draw(1); return;
	case A_LIGHT: light_draw(); return;
	case A_KEYTEST: keytest_draw(); return;
	case A_CHANNELS: channels_draw(); return;
	case A_ZONES: zones_draw(); return;
	case A_SCAN: scan_draw_part(1); return;
	case A_SCOPE: scope_draw_part(1); return;
	case A_WEATHER: weather_draw(); return;
	case A_FM: fm_draw_part(1); return;
	case A_P25: p25_draw(1); return;
	case A_SIGNALS: signals_draw(1); return;
	case A_TEXT: text_draw(1); return;
	case A_CALL: call_open(); return;
	case A_HUNT: hunt_draw(1); return;
	case A_GAME: games_draw(); return;
	case A_DUAL: dual_draw(); return;
	case A_RADIOCHK: radiochk_draw(1); return;
	case A_DMRCHK: dmrchk_draw(1); return;
	case A_REPEAT: repeaters_draw(); return;
	case A_RECENT: recent_draw(); return;
	case A_APRS: aprs_draw(); return;
	case A_PAGER: pager_draw(); return;
	case A_SSTV: sstv_draw(); return;
	case A_SAT: sats_draw(); return;
	case A_CONTACTS: contacts_draw(); return;
	case A_CHEDIT: ched_draw(); return;
	case A_FIND: find_draw(); return;
	case A_VOR: vor_draw(1); return;
	case A_FCOUNT: fcount_draw(1); return;
	case A_TRACKAPP: trackapp_draw(); return;
	case A_WXALERT: wxalert_draw(); return;
	case A_NUMENT: nument_draw(); return;
	}
}

static void open_app(int id)
{
	fm_from_key = 0; fm_list = 0;
	if (screen == S_APP && app_id == A_GW && id != A_GW) gw_leave();
	if (screen == S_APP && app_id == A_SSDV && id != A_SSDV) ssdv_leave();
	if (screen == S_APP && app_id == A_SSTV && id != A_SSTV) { radio_decoders(0); radio_force_fm(0); }	// (EA7JRS)
	screen = S_APP;
	app_id = id;
	if (id == A_CHANNELS) channels_open(radio_zone());
	if (id == A_ZONES) { zmap_build(); zdel_z = -1; zones_list_set(zmap_pos(radio_zone())); }
	if (id == A_SCOPE) scope_open();
	if (id == A_HUNT) { if (hunt_mode) fox_peak = -200; else hunt_start(); }
	if (id == A_TEXT) { radio_text_listen(1); led_unread &= (uint8_t)~2; }
	if (id == A_GAME) games_open();
	if (id == A_TOOLS) tools_list();
	if (id == A_WIRESX) wx_view = 0;	// always open on the node view
	if (id == A_CB) cb_open();
	if (id == A_TONE) tone_open();
	if (id == A_WEATHER) weather_open();
	if (id == A_REPEAT) repeaters_open();
	if (id == A_APRS) { aprs_open(); led_unread &= (uint8_t)~1; }
	if (id == A_PAGER) { pager_open(); led_unread &= (uint8_t)~4; }
	if (id == A_SSTV) sstv_open();
	if (id == A_CONTACTS) { id_edit = 0; list_set(NTGS + C_IDS, 0, contact_row); }
	if (id == A_SAT) { sat_view = -1; sat_tuned = 0; lst_row = 0; sats_open(0); }
	if (id == A_RECENT) { list_set(recent_n, 0, recent_row); lst_small = 1; }
	if (id == A_FIND) find_open();
	if (id == A_VOR) vor_open();
	if (id == A_FCOUNT) { fc_last = 0; fc_same = 0; rf_counter(1); }
	app_draw();
}

static void scope_off_for_tx(void) { if (screen == S_APP && (app_id == A_SCOPE || (app_id == A_HUNT && !hunt_mode))) { scope_stop(); screen = S_HOME; home_draw(); } }

static void open_app(int id);
static int light_home;		// the flashlight came from home (SK2): back there
static void home_live(void);
static void sk2_action(void)		// Settings > SK2 key
{
	switch (settings[SET_SK2].v) {
	case 1: light_home = screen == S_HOME; open_app(A_LIGHT); return;
	case 2: radio_monitor(!radio_monitoring()); toast(radio_monitoring() ? "Monitor on" : "Monitor off"); if (screen == S_HOME) home_pills(); return;
	case 3: if (screen != S_HOME) { screen = S_HOME; home_draw(); } radio_scan(!radio_scanning()); home_live(); return;
	case 4: open_app(A_CALL); return;
	case 5: open_app(A_SMETER); return;
	case 6: toast(radio_roam_now() ? "Looking for a repeater" : "Roaming: on a DMR repeater channel"); return;	// EA7JRS (#66)
	default: fm_button(); return;
	}
}
static void app_leave(void)
{
	radio_decoders(0);
	if (app_id == A_SSTV) radio_force_fm(0);	// (EA7JRS)
	if (app_id == A_APRS) aprs_restore();	// 1.1.3
	if (app_id == A_PAGER) pager_restore();	// 1.2
	if (app_id == A_SSDV) ssdv_leave();	// APRS+ (EA7JRS)
	if (app_id == A_HUNT) rf_atten(0);		// 1.5: the attenuator is Hunt's alone (before scope_stop retunes)
	if (app_id == A_SCOPE || app_id == A_HUNT) scope_stop();
	if (app_id == A_TEXT) radio_text_listen(0);
	screen = S_APPS; apps_draw();
}
#include "calls.inc"

static void app_key(int k)
{
	static uint32_t back_count;
	if (app_id == A_KEYTEST) {			// every key is a test key: Back three times leaves
		if (k == K_BACK && ++back_count >= 3) { back_count = 0; open_app(A_TOOLS); }
		else if (k != K_BACK) back_count = 0;
		return;
	}
	if (app_id == A_CALL) { call_key(k); return; }
	if (app_id == A_WXALERT) { radio_wx_alert_dismiss(); screen = S_HOME; home_draw(); return; }
	if (app_id == A_CHEDIT) { ched_key(k); return; }
	if (app_id == A_ZONES && zr_on) {		// 1.3: typing a zone's new name
		int n = (int)strlen(zr_buf);
		if (k >= K_0 && k <= K_9) multitap(zr_buf, 16, k);
		else if (k == K_HASH) { if (n) zr_buf[n - 1] = 0; mt_tap = -1; }
		else if (k == K_BACK) zr_on = 0;
		else if (k == K_OK) {
			zr_on = 0;
			int ok = n && chans_rename_zone(zone_mine_index(zr_z), zr_buf);
			zones_draw();
			if (n) toast(ok ? "Renamed" : "Not renamed");
			return;
		}
		else return;
		zones_draw();
		return;
	}
	if (app_id == A_NUMENT) { nument_key(k); return; }
	if (k == K_BACK && app_id == A_FIND && find_back()) return;
	if (k == K_BACK && app_id == A_VOR && vor_back()) return;
	if (k == K_BACK && app_id == A_WEATHER && weather_back()) return;
	if (k == K_BACK && (app_id == A_FIND || app_id == A_VOR || app_id == A_FCOUNT || app_id == A_TRACKAPP)) { if (app_id == A_VOR) radio_decoders(0); if (app_id == A_FCOUNT) rf_counter(0); open_app(A_TOOLS); return; }
	if (k == K_SK2 && !(app_id == A_GAME && gm_cur != GM_MENU)) { sk2_action(); return; }	// not in the middle of a game
	if (k == K_BACK && app_id == A_GAME && games_back()) return;
	if (k == K_BACK && app_id == A_FM && fm_list) { fm_list = 0; fm_draw_part(1); return; }
	if (k == K_BACK && app_id == A_FM && fm_n) { fm_n = 0; fm_draw_part(0); return; }
	if (k == K_BACK && app_id == A_P25 && p25_editing) { p25_editing = 0; p25_draw(0); return; }
	if (k == K_BACK && app_id == A_FM && fm_from_key) { fm_from_key = 0; screen = S_HOME; home_draw(); return; }
	if (k == K_BACK && app_id == A_CHANNELS && ch_edit) { int n = (int)strlen(ch_name); if (n) ch_name[n - 1] = 0; else ch_edit = 0; ch_tap = -1; channels_draw(); return; }
	if (k == K_BACK && app_id == A_CONTACTS && id_edit) { id_val /= 10; contacts_draw(); return; }
	if (k == K_BACK && app_id == A_SAT && sat_view >= 0) { int was = sat_view; sat_view = -1; sat_tuned = 0; sats_open(0); for (int i = 0; i < NSATS; i++) if (sat_ord[i] == was) sats_open(i); sats_draw(); return; }
	if (k == K_BACK && app_id == A_PAGER && page_view >= 0) { page_view = -1; pager_draw(); return; }
	if (app_id == A_SSTV && sstv_key(k)) return;	// typing its frequency
	if (k == K_BACK && app_id == A_APRS && aprs_back_key()) return;	// APRS+: inside the APRS app (aprs_ui.inc)
	if (app_id == A_LIGHT) { gfx_clear(C_BG); backlight(1); if (light_home) { light_home = 0; screen = S_HOME; home_draw(); } else open_app(A_TOOLS); return; }	// any key: the light off (the white border too)
	if (k == K_BACK) {
		if (app_id == A_RADIOCHK || app_id == A_DMRCHK || app_id == A_RSSI || app_id == A_TONE || app_id == A_REF || app_id == A_CLONE || app_id == A_SMETER || app_id == A_WAYPT) { if (app_id == A_TONE) tone_leave(0); open_app(A_TOOLS); return; }
		if (app_id == A_MORSE) { if (!morse_back()) open_app(A_TOOLS); return; }
		if (app_id == A_DTMF) { if (!dtmf_back()) open_app(A_TOOLS); return; }
		if (app_id == A_WIRESX) { if (!wiresx_back()) open_app(A_TOOLS); return; }
		if (app_id == A_GW) { if (!gw_back()) open_app(A_TOOLS); return; }
		if (app_id == A_SSDV) { open_app(A_TOOLS); return; }
		if (app_id == A_NET) { open_app(A_TOOLS); return; }
		if (app_id == A_CHANNELS && zone_count() > 1) { open_app(A_ZONES); return; }
		app_leave(); return;
	}
	switch (app_id) {
	case A_RADIOCHK:
		if (k == K_OK && codec_ready()) { toast("Testing codec..."); codec_selftest(); toast_ms = 0; radiochk_draw(1); }
		break;
	case A_DMRCHK: dmrchk_key(k); break;
	case A_CLOCK:
		if (ck_set) {			// the time typed
			if (k >= K_0 && k <= K_9 && ck_n < 10) ck_dig[ck_n++] = (char)('0' + k - K_0);
			else if (k == K_STAR && ck_n) ck_n--;
			else if (k == K_UP || k == K_DOWN) { ck_set = 0; clock_part(1); break; }
			else if (k == K_OK) { if (clock_set_apply()) { ck_set = 0; local_time(); time_known = 1; status_bar(); clock_part(1); toast("Time set"); break; } toast(ck_n == 4 || ck_n == 10 ? "Not a time or a date" : "Type 4 or 10 digits"); }
			clock_part(0);
			break;
		}
		if (k == K_DOWN || k == K_UP) { ck_set = 1; ck_n = 0; clock_part(1); break; }
		if (k == K_HASH) { tm_mode = !tm_mode; clock_part(1); break; }
		if (tm_mode) {
			if (tm_alarm) { tm_alarm = 0; tm_ms = 0; }
			else if (k >= K_0 && k <= K_9 && !tm_run) { tm_set = (tm_set * 10 + (uint32_t)(k - K_0)) % 1000; tm_ms = 0; }
			else if (k == K_OK) { if (!tm_run && !tm_ms) tm_ms = tm_set * 60000u; if (tm_ms) tm_run = !tm_run; }
			else if (k == K_STAR) { tm_run = 0; tm_ms = 0; tm_set = 0; }
			clock_part(0);
			break;
		}
		if (k == K_OK) sw_run = !sw_run;
		if (k == K_STAR) { sw_run = 0; sw_ms = 0; }
		clock_part(0);
		break;
	case A_TOOLS:
		if (list_key(k)) { tool_i = lst_i; tools_draw(); break; }
		tool_i = lst_i;
		if (k != K_OK) break;
		switch (tool_i) {
		case T_GRAPH: open_app(A_RSSI); return;
		case T_TONE: open_app(A_TONE); return;
		case T_MORSE: open_app(A_MORSE); return;
		case T_CHECK: open_app(A_RADIOCHK); return;
		case T_DMRCHK: open_app(A_DMRCHK); return;
		case T_REF: open_app(A_REF); return;
		case T_LIGHT: open_app(A_LIGHT); return;
		case T_CLONE: open_app(A_CLONE); return;
		case T_SMETER: open_app(A_SMETER); return;
		case T_WAYPT: open_app(A_WAYPT); return;
		case T_DTMF: open_app(A_DTMF); return;
		case T_WIRESX: open_app(A_WIRESX); return;
		case T_GW: open_app(A_GW); return;
		case T_SSDV: open_app(A_SSDV); return;
		case T_NET: open_app(A_NET); return;
		case T_TRACK: open_app(A_TRACKAPP); return;
		case T_FCOUNT: open_app(A_FCOUNT); return;
		case T_VOR: open_app(A_VOR); return;
		case T_FIND: open_app(A_FIND); return;
		case T_ABOUT: screen = S_ABOUT; ui_redraw(); return;
		case T_REV: case T_TALK: {
			int m = tool_i == T_REV ? 1 : 2;
			if (!radio_has_split()) { toast("No repeater split here"); return; }
			radio_repeater_mode(radio_repeater_mode_get() == m ? 0 : m);
			list_row(tool_i);
			toast(radio_repeater_mode_get() == 1 ? "Reverse on" : radio_repeater_mode_get() == 2 ? "Talkaround on" : "Repeater normal");
			return;
		}
		case T_SAVE: {
			if (!radio_is_vfo()) { toast("Use VFO first (SK1)"); return; }
			int n = radio_save_vfo();
			if (n) { char t[80], *p = put_s(t, "In Memories as ch "); put_u(p, (uint32_t)n, 1, ' '); toast(t); }	// 1.1.3: says where it went
			else toast("Memories are full");
			return;
		}
		}
		break;
	case A_TONE:
		if (k == K_OK) { int f = tonefind.kind; tone_leave(1); toast(f ? "Kept: receive and transmit" : "Nothing found"); open_app(A_TOOLS); return; }
		tone_key(k);
		break;
	case A_RSSI:
		if (k == K_OK) { gr_scale_auto = !gr_scale_auto; if (!gr_scale_auto) { gr_lo = -130; gr_hi = -40; } graph_draw(1); }
		if (k == K_UP || k == K_DOWN) { gr_win = (gr_win + (k == K_UP ? 1 : 4)) % 5; graph_draw(1); }
		break;
	case A_MORSE: morse_key(k); return;
	case A_REF: ref_key(k); return;
	case A_CLONE: clone_key(k); return;
	case A_SMETER: if (k == K_OK) { sm_peak = -999; smeter_draw(0); }
		if (k == K_HASH) { if (sm_ref > -999) { sm_ref = -999; toast("Antenna check off"); } else { sm_ref = rf.dbm; toast("Antenna A saved: swap"); } smeter_draw(0); }
		return;
	case A_WAYPT: waypt_key(k); return;
	case A_DTMF: dtmf_key(k); return;
	case A_WIRESX: wiresx_key(k); return;
	case A_GW: gw_key(k); return;
	case A_SSDV: ssdv_key(k); return;
	case A_NET: net_key(k); return;
	case A_FIND: find_key(k); return;
	case A_TRACKAPP: trackapp_key(k); return;
	case A_FCOUNT: if (k == K_OK && fc_last) { int was = vfo_clean(); rf_counter(0); radio_vfo(fc_last * 10u); screen = S_HOME; home_draw(); vfo_clean_note(was); } return;
	case A_VOR: vor_key(k); return;
	case A_CB:
		if (list_key(k)) { cb_i = lst_i; cb_draw(); break; }
		cb_i = lst_i;
		if (k == K_OK) { int was = vfo_clean(); radio_vfo(cb_hz(cb_i)); screen = S_HOME; home_draw(); vfo_clean_note(was); return; }
		break;
	case A_CHANNELS:
		if (ch_edit) {				// renaming a memory: multi-tap letters
			int n = (int)strlen(ch_name);
			if (k >= K_0 && k <= K_9) {
				static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
				int d = k - K_0, m = (int)strlen(nt[d]);
				if (d == ch_tap && ch_tap_ms < 1000 && n) { ch_tapi = (ch_tapi + 1) % m; ch_name[n - 1] = nt[d][ch_tapi]; }
				else if (n < 11) { ch_tapi = 0; ch_name[n] = nt[d][0]; ch_name[n + 1] = 0; }
				ch_tap = d; ch_tap_ms = 0;
			} else if (k == K_OK) { if (n) radio_rename(lst_i, ch_name); ch_edit = 0; channels_open(ZONE_MEM); toast("Renamed"); }
			channels_draw(); return;
		}
		if (channels_key11(k)) return;
		if (k == K_8 && ch_zone == ZONE_MEM && dmr_offer[0]) {	// save the channel someone shared
			char nm[17] = ""; uint32_t v[5] = { 0 }; int f = 0, n = 0; const char *s = dmr_offer;
			while (*s && *s != '|' && n < 12) nm[n++] = *s++;
			nm[n] = 0;
			while (*s && f < 5) { s++; uint32_t x = 0; while (*s >= '0' && *s <= '9') x = x * 10 + (uint32_t)(*s++ - '0'); v[f++] = x; }
			int w = *s == '|' ? s[1] == '1' : 1;
			if (f >= 2 && radio_mem_add(nm, v[0], v[1], (uint16_t)v[2], (uint16_t)v[3], w)) { dmr_offer[0] = 0; channels_open(ZONE_MEM); toast("Shared channel saved"); }
			else toast("Memories full or bad channel");
			channels_draw(); return;
		}
		if (k == K_0 && lst_n) {			// share this channel over DMR (to the talk group you're on)
			const chan_t *c = zone_chan(ch_zone, lst_i);
			char t[80], *p = put_s(t, "#WXH ");
			for (int i = 0; i < 12 && c->name[i]; i++) *p++ = c->name[i] == '|' ? ' ' : c->name[i];
			*p++ = '|'; p = put_u(p, c->rx, 1, ' '); *p++ = '|'; p = put_u(p, c->tx, 1, ' '); *p++ = '|'; p = put_u(p, c->rx_tone, 1, ' ');
			*p++ = '|'; p = put_u(p, c->tx_tone, 1, ' '); *p++ = '|'; *p++ = c->wide ? '1' : '0'; *p = 0;
			if (rv.mode != 1) { toast("Sharing goes over DMR: switch to DMR"); return; }
			toast(radio_text_send(t) ? "Channel shared" : radio_tx_why());
			return;
		}
		if (k == K_HASH && ch_zone == ZONE_MEM && lst_n) { ch_edit = 1; ch_name[0] = 0; ch_tap = -1; channels_draw(); return; }
		if (k == K_OK && lst_n) { radio_select(ch_zone, lst_i); screen = S_HOME; home_draw(); return; }
		if (k == K_STAR && ch_zone == ZONE_MEM && lst_n) {
			radio_delete(ZONE_MEM, lst_i);
			channels_open(ZONE_MEM); channels_draw(); toast("Deleted"); return;
		}
		if ((k == K_P1 || k == K_P2) && zone_count() > 1) {
			channels_open(zmap_step(ch_zone, k == K_P2 ? 1 : -1));	// 1.1.3: the shown zones only
			channels_draw(); return;
		}
		if (list_key(k)) channels_draw();
		break;
	case A_ZONES:
		if (zones_key11(k)) return;
		if (k == K_OK && lst_n) { channels_open(zmap[lst_i]); app_id = A_CHANNELS; channels_draw(); return; }
		if (k == K_STAR && lst_n && zone_is_mine(zmap[lst_i])) {	// 1.1.3: delete one of your zones (* twice)
			int z = zmap[lst_i];
			if (zdel_z != z || del_ms > 3000) { zdel_z = z; del_ms = 0; zones_draw(); return; }
			toast("Deleting...");
			int ok = radio_delete_zone(z);	// 1.2: the zone in use follows the numbers
			zdel_z = -1;
			zmap_build(); zones_list_set(lst_i < zmap_n ? lst_i : zmap_n - 1);
			toast(ok ? "Zone deleted" : "Couldn't delete it"); zones_draw(); return;
		}
		if (k == K_0 && lst_n) {		// 1.3: in channel mode, or out of it
			int z = zmap[lst_i], on = !radio_zone_ch(z);
			zdel_z = -1;
			if (!radio_zone_ch_set(z, on)) { toast("Couldn't save that"); return; }
			// 1.3.1: ticked while the radio is on a zone that isn't ticked (or on the VFO): the radio goes to it, its
			// first channel, so home shows the zone just picked (it stayed on the old zone before)
			int moved = on && zone_len(z) && (radio_is_vfo() || !radio_zone_ch(radio_zone()));
			if (moved) radio_select(z, 0);
			zones_draw();
			toast(!on ? "Out of channel mode" : moved ? "In channel mode: on this zone now" : radio_zone_ch_count() > 1 ? "In channel mode with the others" : zone_len(z) ? "In channel mode" : "In channel mode (no channels yet)");
			return;
		}
		if (k == K_7 && lst_n && zone_is_mine(zmap[lst_i])) {	// 1.3: rename one of your zones
			zr_z = zmap[lst_i]; zr_on = 1; mt_tap = -1;
			strncpy(zr_buf, zone_name(zr_z), 16); zr_buf[16] = 0;
			zones_draw(); return;
		}
		if (k == K_STAR && lst_n) {		// 1.3: not one of yours: say why * does nothing here
			int z = zmap[lst_i];
			toast(z == 0 ? "Built in. Settings can hide it" : z == ZONE_MEM ? "Open it: * deletes a memory" : z == ZONE_RPT ? "Loaded from the PC page"
				: zone_is_codeplug(z) ? "Old zone: 5 copies it" : "Part of this firmware");
			return;
		}
		if (k == K_5 && lst_n && zone_is_codeplug(zmap[lst_i])) {	// 1.1.3: an old radio zone into your zones
			toast("Copying...");
			int nz = radio_copy_zone(zmap[lst_i]);
			zmap_build(); zones_list_set(nz >= 0 ? zmap_pos(nz) : lst_i);
			toast(nz >= 0 ? "Copied to your zones" : "No room for another zone"); zones_draw(); return;
		}
		zdel_z = -1;
		if (list_key(k) || k == K_UP || k == K_DOWN) zones_draw();	// 1.2: the hint line follows the zone picked (it kept the last one's)
		break;
	case A_SCAN:
		if (k == K_OK) radio_scan(!radio_scanning());
		else if (k == K_UP || k == K_DOWN) radio_step(k == K_UP ? 1 : -1);
		scan_draw_part(0);
		break;
	case A_SCOPE: if (scope_key(k)) return; break;
	case A_WEATHER: if (weather_key(k)) return; break;
	case A_SIGNALS:
		if (k == K_STAR) { an_clear(); signals_draw(1); }
		return;
	case A_TEXT: text_key(k); return;
	case A_HUNT:
		if (k == K_HASH) { hunt_mode = !hunt_mode; if (hunt_mode) { scope_stop(); fox_peak = -200; } else hunt_start(); hunt_draw(1); return; }
		if (k == K_STAR && hunt_mode) { fox_peak = -200; hunt_draw(0); return; }
		if (k == K_OK && !hunt_mode && hunt_found > -200) { vfo_clean(); scope_stop(); radio_vfo(hunt_found_hz); screen = S_HOME; home_draw(); detect_start(); return; }
		if (k >= K_1 && k <= K_6 && !hunt_mode && k - K_1 < hunt_n) { vfo_clean(); scope_stop(); radio_vfo(hunt_list[k - K_1].hz); screen = S_HOME; home_draw(); detect_start(); return; }	// 1.5
		if (k == K_STAR && !hunt_mode && hunt_n) { hunt_n = 0; hunt_draw(1); toast("List cleared"); return; }
		if (k == K_0) {				// 1.5 (Discord, Eric): the attenuator, for a strong transmitter close by
			rf_atten(!rf_atten_on());
			if (hunt_mode) rf_quick_tune(rv.hz);	// (the sweep takes it at its next step)
			fox_peak = -200;
			toast(rf_atten_on() ? "Attenuator on: for close by" : "Attenuator off");
			hunt_draw(1);
			return;
		}
		return;
	case A_GAME: games_key(k); return;
	case A_P25:
		if (p25_editing) {			// typing the talk group
			if (k >= K_0 && k <= K_9 && p25_tg_edit < 6554) p25_tg_edit = p25_tg_edit * 10 + (uint32_t)(k - K_0);
			else if (k == K_OK || k == K_STAR) {
				if (p25_tg_edit >= 1 && p25_tg_edit <= 65535) { radio_set_p25(radio_p25_nac(), (uint16_t)p25_tg_edit); p25_save_tx(); }
				p25_editing = 0;
			}
			p25_draw(0);
			return;
		}
		if (k == K_STAR) { p25_editing = 1; p25_tg_edit = 0; p25_draw(0); return; }
		if (k == K_HASH) {			// NAC: the one heard on this frequency, the default 293, the next ones
			uint16_t n = radio_p25_nac();
			uint16_t heard = p25.nac && p25.nac != 0xF7E ? p25.nac : 0x293;
			n = n != heard ? heard : n == 0x293 ? 0x001 : 0x293;
			radio_set_p25(n, radio_p25_tg()); p25_save_tx();
			toast(n == heard && heard != 0x293 ? "NAC from the air" : "NAC set");
			p25_draw(1);
			return;
		}
		if (k == K_0 && rv.mode == 2) {	// trunking: this frequency is the control channel
			int now = !radio_trunking();
			radio_trunk(now);
			toast(now ? "Trunking on" : "Trunking off");
			p25_draw(1);
			return;
		}
		if (k == K_1 && rv.mode == 2) {	// every talk group / only the TX one / every one with the TX one first
			static int f;
			f = (f + 1) % 3;
			radio_trunk_filter(f == 1 ? radio_p25_tg() : 0);
			radio_trunk_priority(f == 2 ? radio_p25_tg() : 0);
			toast(f == 1 ? "Your talk group only" : f == 2 ? "All, yours first" : "Every talk group");
			p25_draw(0);
			return;
		}
		if (k == K_4 && rv.mode == 2) {	// skip the talk group playing now
			toast(radio_trunk_lockout() ? "Talk group skipped" : "Nothing playing to skip");
			p25_draw(0);
			return;
		}
		if (k == K_5 && rv.mode == 2) {	// hold: only the talk group playing now / back to all
			uint32_t thz; uint16_t ttg;
			if (radio_trunk_filter_tg()) { radio_trunk_filter(0); toast("Every talk group"); }
			else if (radio_trunk_voice(&thz, &ttg) && ttg) { radio_trunk_filter(ttg); toast("Holding this talk group"); }
			else toast("Nothing playing to hold");
			p25_draw(0);
			return;
		}
		if ((k == K_2 || k == K_3) && rv.mode == 2) {	// the systems to scan: add this control channel / clear
			uint32_t sys[4]; int n = 0;
			for (int i = 0; i < 4; i++) { uint32_t h = 0; for (int b = 0; b < 4; b++) h = h << 8 | saved.x[4 + 4 * i + b]; if (h) sys[n++] = h; }
			if (k == K_3) n = 0;
			else if (n < 4) { int dup = 0; for (int i = 0; i < n; i++) dup |= sys[i] == rv.hz; if (!dup) sys[n++] = rv.hz; }
			for (int i = 0; i < 4; i++) for (int b = 0; b < 4; b++) saved.x[4 + 4 * i + b] = (uint8_t)(i < n ? sys[i] >> (24 - 8 * b) : 0);
			settings_dirty();
			radio_trunk_systems(sys, n);
			char t[80], *p = put_s(t, "Systems: "); put_u(p, (uint32_t)n, 1, ' ');
			toast(n ? t : "System list cleared");
			p25_draw(0);
			return;
		}
		if (k == K_OK) { p25_set(rv.mode != 2); p25_draw(1); return; }
		if ((k == K_UP || k == K_DOWN) && rv.mode == 2) { radio_step(k == K_UP ? 1 : -1); p25_draw(0); return; }
		break;
	case A_FM:
		if (k >= K_0 && k <= K_9 && !fm_list) {
			if (fm_n < 4) fm_dig[fm_n++] = (char)('0' + k - K_0);
			int want = fm_dig[0] == '1' ? 4 : 3;		// 101.1 has four digits, 99.9 three
			if (fm_n < want) { fm_draw_part(0); return; }
			k = K_HASH;				// complete: tune it
		}
		if (fm_n && (k == K_HASH || k == K_OK)) {
			uint32_t v = 0; for (int i = 0; i < fm_n; i++) v = v * 10 + (uint32_t)(fm_dig[i] - '0');
			fm_n = 0;
			v *= 100;					// tenths of a MHz to kHz
			if (v >= 65000 && v <= 108000) {
				fm_khz = v;
				if (!fm_on) fm_toggle(); else bcast_tune(fm_khz);
				saved.fm_khz = fm_khz; settings_dirty();
			} else toast("65.0 to 108.0 MHz");
			fm_draw_part(0);
			return;
		}
		if (fm_n && k == K_STAR) { fm_n--; fm_draw_part(0); return; }	// *: delete a digit
		if (fm_list) {	// the presets: Up/Down pick, OK or a digit tunes, * deletes, Back closes
			int n = fmp_count(saved.x + 166);
			if (k >= K_1 && k <= K_9 + 0 && k - K_1 < n) fm_sel = k - K_1, k = K_OK;
			if (k == K_0 && n == FMP_N) fm_sel = 9, k = K_OK;
			if (k == K_UP || k == K_DOWN) { if (n) fm_sel = (fm_sel + (k == K_UP ? n - 1 : 1)) % n; }
			else if (k == K_STAR && n) { fmp_del(saved.x + 166, fm_sel); if (fm_sel && fm_sel >= n - 1) fm_sel--; settings_dirty(); }
			else if (k == K_OK && n) {
				fm_khz = (uint32_t)fmp_get(saved.x + 166, fm_sel) * 100; fm_list = 0;
				if (!fm_on) fm_toggle(); else bcast_tune(fm_khz);
				saved.fm_khz = fm_khz; settings_dirty(); fm_draw_part(1); return;
			}
			fm_draw_part(0); return;
		}
		if (k == K_STAR) { fm_list = 1; fm_sel = 0; fm_draw_part(1); return; }
		if (k == K_HASH) {
			int r = fmp_add(saved.x + 166, fm_khz);
			if (r > 0) settings_dirty();
			toast(r > 0 ? "Saved as a preset" : r < 0 ? "Already a preset" : "Presets full (10)");
			return;
		}
		if (k == K_OK) { fm_toggle(); return; }
		if (fm_on && (k == K_UP || k == K_DOWN)) bcast_seek(k == K_UP);
		if (k == K_P1 || k == K_P2) {
			fm_khz = k == K_P2 ? fm_khz + 100 : fm_khz - 100;
			if (fm_khz > 108000) fm_khz = 65000;		// 65-108 MHz (65-76: the old OIRT band, 76-88: Japan)
			if (fm_khz < 65000) fm_khz = 108000;
			bcast_tune(fm_khz);
		}
		saved.fm_khz = fm_khz; settings_dirty();
		fm_draw_part(0);
		break;
	case A_REPEAT:
		if (k == K_OK && lst_n) { radio_select(ZONE_RPT, lst_i); screen = S_HOME; home_draw(); return; }
		list_key(k); repeaters_draw();
		break;
	case A_RECENT:
		if (k == K_OK && lst_n) { int was = vfo_clean(); radio_vfo(recent[lst_i].hz); screen = S_HOME; home_draw(); vfo_clean_note(was); return; }
		if (k == K_HASH && lst_n && recent[lst_i].src) { uint32_t id = recent[lst_i].src; open_app(A_CALL); cl_num = id; cl_dial(id); return; }
		if (list_key(k)) recent_draw();
		break;
	case A_APRS: aprs_key(k); break;
	case A_GPS: gps_key(k); break;
	case A_CONTACTS:
		if (id_edit) {
			uint32_t mx = id_max[id_edit - 1];
			if (k >= K_0 && k <= K_9 && id_val * 10 + (uint32_t)(k - K_0) <= mx) id_val = id_val * 10 + (uint32_t)(k - K_0);
			else if (k == K_OK) {
				int w = id_edit - 1;
				if (w == 0) saved.dmr_id = id_val;
				else if (w == 1 && id_val) saved.nxdn_id = (uint16_t)id_val;
				else if (w == 2 && id_val) saved.nxdn_tg = (uint16_t)id_val;
				else if (w == 3) saved.nxdn_ran = (uint8_t)id_val;
				else if (w == 4 && id_val) { saved.x[0] = (uint8_t)(id_val >> 8); saved.x[1] = (uint8_t)id_val; analog_apply(); }
				else if (w == 7) {
					int t = crypt_type();
					if (t == PRIV_BASIC || t == PRIV_ANYTONE) { uint32_t v = t == PRIV_BASIC && (id_val < 1 || id_val > 255) ? 1 : id_val; saved.x[65] = (uint8_t)(v >> 8); saved.x[66] = (uint8_t)v; }
					else saved.x[67] = (uint8_t)(id_val > 255 ? 255 : id_val);
					ui_crypt_apply();
				}
				settings_dirty(); id_edit = 0; list_set(NTGS + C_IDS, w, contact_row);
			}
			contacts_draw();
			return;
		}
		if (k == K_OK && lst_i == 5) { dmr_emergency = !dmr_emergency; toast(dmr_emergency ? "DMR calls go out as emergency" : "Emergency off"); list_set(NTGS + C_IDS, 5, contact_row); contacts_draw(); return; }
		if (k == K_OK && lst_i == 6) { saved.x[64] = (uint8_t)((saved.x[64] + 1) % PRIV_N); ui_crypt_apply(); settings_dirty(); list_set(NTGS + C_IDS, 6, contact_row); contacts_draw(); return; }
		if (k == K_OK && lst_i == 8) {
			if (!crypt_type()) { toast("Choose a privacy type first"); return; }
			saved.x[100] = !saved.x[100]; ui_crypt_apply(); settings_dirty();
			toast(crypt_tx_on() ? "Your DMR calls go out encrypted" : "Your DMR calls go out clear");
			list_set(NTGS + C_IDS, 8, contact_row); contacts_draw(); return;
		}
		if (k == K_OK && lst_i == 7 && !crypt_type()) { toast("Choose a privacy type first"); return; }
		if (k == K_OK && lst_i < C_IDS) { id_edit = lst_i + 1; id_val = 0; contacts_draw(); return; }	// typed fresh
		if (k == K_OK) {
			uint32_t id = tgs[lst_i - C_IDS].id;
			settings[SET_TG].v = TG_CUSTOM; memcpy(&saved.x[130], &id, 4);	// a talk group not in the short list: kept as Custom
			for (int t = 0; t < 12; t++) if (tg_ids[t] == id) settings[SET_TG].v = (uint8_t)t;
			settings[SET_MODE].v = 1;
			saved.v[SET_TG] = settings[SET_TG].v; saved.v[SET_MODE] = 1; settings_dirty();
			int was = 0;
			if (!radio_is_vfo()) { was = vfo_clean(); radio_toggle_vfo(); }
			radio_set_dmr(1, settings[SET_CC].v, settings[SET_TS].v + 1, id);
			screen = S_HOME; home_draw(); vfo_clean_note(was);
			return;
		}
		if (list_key(k)) contacts_draw();
		break;
	case A_SAT: sats_key(k); break;
	case A_PAGER:
		if (page_view >= 0) { if (k == K_BACK) { page_view = -1; pager_draw(); } return; }
		if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) { pfx_key(k); pager_draw(); return; }
		if (k == K_P1 || k == K_P2) { pager_i = (pager_i + (k == K_P2 ? 1 : NPAGER - 1)) % NPAGER; radio_vfo(pager_freq(pager_i)); pager_draw(); return; }
		if (k == K_OK && lst_n) { page_view = lst_i; pager_draw(); return; }
		if (list_key(k)) pager_draw();
		break;
	case A_DUAL:
		dual_key(k);
		dual_draw();
		break;
	}
}

// ---- settings: iOS grouped rows, a coloured icon square, the value and a chevron ----
#define ROWS 5
#define ROW_H 46
#define GRP_Y 52

// Settings come in groups: the first page lists them (Channel, FM, DMR ...), OK opens one
static const char *const grp_name[] = { "Channel", "FM", "DMR & digital", "Display & sound", "Lock & power", "Scan & more", "Keys", "Zones & region", "About",
	"CTCSS", "DCS" };	// 1.2.1: the last two are pages opened from the FM group, not groups of the first page
static const uint8_t grp_icon[] = { IC_RADIO, IC_FM, IC_P25, IC_WEATHER, IC_TOOLS, IC_GPS, IC_RADIO, IC_ZONES, IC_RADIO };
static const color_t grp_color[] = { C_BLUE, C_PINK, C_PURPLE, C_ORANGE, C_RED, C_GREEN, C_TEAL, C_TEAL, C_GRAY };
static const int8_t grp_rows[][18] = {
	{ SET_MODE, SET_SQ, SET_STEP, SET_BW, SET_OFFS, SET_AUTOOFS, SET_POWER, SET_HIPOW, SET_TOT, SET_BUSY, -1 },
#ifdef WAVEX_VOX
	{ SET_CTCSSM, SET_DCSM, SET_ROGER, SET_ROGLVL, SET_MIC, SET_FMRXG, SET_VOX, SET_MDC, SET_DTMFLEAD, -1 },
#else	// 1.5: no VOX for now (it is being reworked on the mic level the factory program reads)
	{ SET_CTCSSM, SET_DCSM, SET_ROGER, SET_ROGLVL, SET_MIC, SET_FMRXG, SET_MDC, SET_DTMFLEAD, -1 },
#endif
	{ SET_CC, SET_TS, SET_TG, SET_TRUNK, SET_ROAM, SET_ROAMLVL, SET_ROAMT, SET_PERMIT, SET_MICD, SET_DLEVEL, SET_DRXG, SET_DECODE, SET_CALLCH, SET_SHAREPOS, SET_TALIAS, SET_DREPLY, SET_TXTFMT, -1 },
	{ SET_THEME, SET_BRIGHT, SET_LIGHT, SET_DIM, SET_LED, SET_HOURS, SET_TZ, SET_BOOTSND, SET_ENDBEEP, SET_PAGERMODE, SET_PAGEALERT, -1 },
	{ SET_AUTOLOCK, SET_PIN, SET_APO, SET_SLEEP, SET_SAVER, SET_WDOG, SET_LATCH, SET_BTRIM, -1 },
	{ SET_SCANRES, SET_SCANALL, SET_PRIOW, SET_SCANBOOT, SET_WXALERT, SET_TRACK, SET_SATALARM, SET_WIDERX, SET_TRIM, SET_GPS, SET_TEXTBG, SET_PORT, -1 },
	{ SET_SK1K, SET_SK2, SET_SK1L, SET_SK2L, SET_P1L, SET_P2L, -1 },
	{ SET_ZWX, SET_ZOLD, SET_TZ, SET_REGION, SET_APRSF, SET_APATH, SET_CBREG, -1 },	// 1.1.3, 1.2 the APRS path
	{ -1 },
	{ SET_RTONE, SET_TONE, -1 },		// [NGRP]: the CTCSS page
	{ SET_RDCS, SET_DCS, -1 },		// [NGRP + 1]: the DCS page
};
#define NGRP 9
// set_grp -1: the group list; else the open group (set_grp_i: where the list was)
static int set_n(void) { if (set_grp < 0) return NGRP; int n = 0; while (grp_rows[set_grp][n] >= 0) n++; return n; }
static int set_id(int i) { return grp_rows[set_grp][i]; }	// the setting on row i of the open group
// What row i of the open page shows: its name, its value ("" on the first page), its icon and colour
static const char *set_text(int i, const char **val, int *icon, color_t *col)
{
	static char tzs[12], rs[10], trs[12];
	*val = "";
	if (set_grp < 0) { *icon = grp_icon[i]; *col = grp_color[i]; return grp_name[i]; }
	const setting_t *st = &settings[set_id(i)];
	*icon = st->icon; *col = st->color;
	if (set_id(i) == SET_TZ && st->v == TZ_CUSTOM) { put_utc_off(tzs, tz_custom()); *val = tz_custom() ? tzs + 3 : tzs; }	// 1.3: the offset itself ("+5:45")
	else if (set_id(i) == SET_REGION && !st->v) { char *q = put_s(rs, "Auto: R"); *q++ = (char)('0' + ui_region()); *q = 0; *val = rs; }
	else if (set_id(i) == SET_TRIM) {		// 1.5 (#67): "+1.3" (ppm: the hint says so; with it the name had no room)
		int t = trim_tenths(), a = t < 0 ? -t : t; char *q = trs;
		if (!t) *q++ = '0'; else { *q++ = t < 0 ? '-' : '+'; q = put_u(q, (uint32_t)(a / 10), 1, ' '); *q++ = '.'; *q++ = (char)('0' + a % 10); }
		*q = 0; *val = trs;
	}
	else if (st->n) *val = st->values[st->v];
	else if (set_id(i) == SET_CTCSSM) *val = settings[SET_RTONE].v || settings[SET_TONE].v ? "On" : "Off";
	else if (set_id(i) == SET_DCSM) *val = settings[SET_RDCS].v || settings[SET_DCS].v ? "On" : "Off";
	return st->name;
}
// 1.5 (Discord: "the same font size for all lists"): the rows on screen all in one size, the big one when every name
// fits beside its value, else the small one for all of them (it was chosen row by row, so a long name such as "Display
// & sound" stood smaller than the rows round it). A value that changes the choice draws the page again
static int set_small, set_drawing;
static int set_page_small(void)
{
	int n = set_n();
	for (int i = set_top; i < set_top + ROWS && i < n; i++) {
		const char *val; int icon; color_t col;
		const char *name = set_text(i, &val, &icon, &col);
		if (gfx_text_w(&f_med, name) > 190 - gfx_text_w(&f_small, val) - 8 - 56) return 1;
	}
	return 0;
}
static void settings_draw(void);
static void set_row(int i)
{
	int r = i - set_top, n = set_n();
	if (r < 0 || r >= ROWS || i >= n) return;
	if (!set_drawing && set_page_small() != set_small) { settings_draw(); return; }
	int y = GRP_Y + r * ROW_H, sel = i == set_i;
	color_t bg = sel ? C_SELBG : C_CARD;
	int last = i + 1 >= n || r + 1 >= ROWS;
	gfx_round_tb(6, y, 208, ROW_H, 14, C_CARD, C_BG, r == 0, last);
	if (sel) gfx_round(8, y + 2, 204, ROW_H - 4, 12, C_SELBG, C_CARD);
	const char *val; int icon; color_t col;
	const char *name = set_text(i, &val, &icon, &col);
	gfx_round(16, y + 8, 30, 30, 8, col, bg);
	gfx_icon(21, y + 13, icons_small[icon], ICON_SMALL, C_WHITE, col);
	int vw = gfx_text_w(&f_small, val), room = 190 - vw - 8 - 56;	// the name gets what the value leaves
	color_t nc = SEL_TX(C_TEXT, sel);
	if (!set_small && gfx_text_w(&f_med, name) <= room) gfx_text(&f_med, 56, y + 12, name, nc, bg);
	else text_fit(&f_small, 56, y + 14, name, nc, bg, 56 + room);	// 1.5: the whole page small when a name needs it
	chevron(196, y + (ROW_H - 11) / 2, SEL_TX(C_DIM, sel), bg);
	if (val[0]) gfx_text_r(&f_small, 190, y + 14, val, sel ? C_SELTX : C_DIM, bg);
	if (!sel && r + 1 < ROWS && i + 1 < n && i + 1 != set_i) gfx_fill(56, y + ROW_H - 1, 150, 1, C_SEP);
}
static void set_row_id(int id)	// a setting's row, if it is on the open page
{
	if (set_grp < 0) return;
	for (int i = 0; grp_rows[set_grp][i] >= 0; i++) if (grp_rows[set_grp][i] == id) set_row(i);
}

#ifdef WAVEX_VOX
// 1.5 (with WAVEX_VOX): under the VOX row, what VOX hears: the mic level (ADC channel 1) as a number and a
// bar, with the chosen level's mark (green past it). Redrawn 5 times a second while the row is chosen (ui_tick), the
// bar's two parts painted side by side (no clearing first: issue #74)
static int vox_row_on(void) { return screen == S_SETTINGS && set_grp >= 0 && set_i < set_n() && set_id(set_i) == SET_VOX; }
static void vox_meter_draw(int full)
{
	static const char *shown;	// the line's text, or 0 for the bar
	int y = GRP_Y + ROWS * ROW_H + 4, lv = settings[SET_VOX].v % 6, m = lv ? vox_meter() : -1;
	const char *h = !lv ? "VOX off. P2: level 1 (most sensitive)" : rv.tx ? (rv.vox ? "VOX is transmitting" : "Transmitting") :
		m < 0 ? (radio_digital() ? "VOX works on FM channels" : "Mic level not read yet") : 0;
	if (h) {
		if (full || h != shown) gfx_text_box(&f_tiny, 0, y, SAFE_W, 18, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 2, h, !lv ? C_DIM : rv.tx ? C_RED : C_ORANGE, C_BG);
		shown = h;
		return;
	}
	// "Mic 123" then a bar over 60 .. 260 (the five levels' marks at 114 .. 171)
	const int bx = 74, bw = 140, lo = 60, hi = 260;
	char t[16]; char *p = put_s(t, "Mic "); put_u(p, (uint32_t)m, 1, ' ');
	gfx_item_t it[1] = { { &f_tiny, 8, (int16_t)(y + 2), C_DIM, t } };
	gfx_text_panel(0, y, bx - 4, 18, C_BG, it, 1);	// (the number in one go: it changes 5 times a second)
	if (full || shown) gfx_fill(bx - 4, y, SAFE_W - bx + 4, 18, C_BG);
	shown = 0;
	int thr = vox_thr(lv);
	int fill = (m < lo ? 0 : m > hi ? hi - lo : m - lo) * bw / (hi - lo), mark = (thr - lo) * bw / (hi - lo);
	if (mark > bw - 2) mark = bw - 2;
	if (fill > 0) gfx_fill(bx, y + 4, fill, 10, m > thr ? C_GREEN : C_BLUE);
	if (fill < bw) gfx_fill(bx + fill, y + 4, bw - fill, 10, C_CARD);
	gfx_fill(bx + mark, y + 2, 2, 14, C_TEXT);
}
#endif
static void set_hint(void)	// the keys, under the rows (1.5: the Time zone row's # types an offset)
{
#ifdef WAVEX_VOX
	if (vox_row_on()) { vox_meter_draw(1); return; }
#endif
	const char *h = set_grp < 0 ? "DM-32  WaveX " VERSION : set_i < set_n() && set_id(set_i) == SET_TZ ? "OK P2: next   P1: back   #: UTC offset" :
		set_i < set_n() && set_id(set_i) == SET_TRIM ? "P2: +0.1 ppm   P1: -0.1 ppm   #: 0" : "OK P2: next   P1: back one   #: off";
	gfx_text_box(&f_tiny, 0, GRP_Y + ROWS * ROW_H + 4, SAFE_W, 18, (SAFE_W - gfx_text_w(&f_tiny, h)) / 2, 2, h, C_DIM, C_BG);
}
static void settings_draw(void)
{
	set_small = set_page_small(); set_drawing = 1;
	gfx_fill(0, GRP_Y, SAFE_W, ROWS * ROW_H + 24, C_BG);
	app_title(set_grp < 0 ? "Settings" : grp_name[set_grp]);
	int n = set_n(), rows = n - set_top < ROWS ? n - set_top : ROWS;
	gfx_round(6, GRP_Y, 208, rows * ROW_H, 14, C_CARD, C_BG);
	for (int i = set_top; i < set_top + rows; i++) set_row(i);
	set_drawing = 0;
	if (set_grp >= NGRP && !radio_is_vfo()) {	// 1.2.1: these two pages set the VFO; on a channel, say so
		gfx_text_c(&f_tiny, SAFE_W / 2, GRP_Y + 2 * ROW_H + 14, "This sets the VFO.", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, GRP_Y + 2 * ROW_H + 30, "A channel keeps its own tone or code.", C_DIM, C_BG);
	}
	set_hint();
}

static void settings_key(int k)
{
	int old = set_i, n = set_n();
	if (k == K_BACK) {
		if (set_par >= 0) { set_grp = set_par; set_i = set_par_i; set_top = set_par_top; set_par = -1; settings_draw(); return; }
		if (set_grp >= 0) { set_i = set_grp; set_top = set_grp_i; set_grp = -1; settings_draw(); return; }
		screen = S_APPS; apps_draw(); return;
	}
	if (k == K_DOWN) set_i = (set_i + 1) % n;
	else if (k == K_UP) set_i = (set_i + n - 1) % n;
	else if (set_grp < 0) {
		if (k != K_OK) return;
		if (grp_rows[set_i][0] < 0) { screen = S_ABOUT; ui_redraw(); return; }	// About
		set_grp_i = set_top; set_grp = set_i; set_i = set_top = 0; settings_draw(); return;
	} else if (k == K_P2 || k == K_P1 || k == K_OK || k == K_HASH) {
		int id = set_id(set_i);
		setting_t *s = &settings[id];
		if (id == SET_CTCSSM || id == SET_DCSM) {	// 1.2.1: its own page (Receive, Transmit); # here turns both off
			int rx = id == SET_CTCSSM ? SET_RTONE : SET_RDCS, tx = id == SET_CTCSSM ? SET_TONE : SET_DCS;
			if (k == K_HASH) { settings[rx].v = settings[tx].v = 0; settings_apply(rx); settings_apply(tx); set_row(set_i); return; }
			if (k == K_P1) return;
			set_par = set_grp; set_par_i = set_i; set_par_top = set_top;
			set_grp = NGRP + (id == SET_DCSM); set_i = set_top = 0; settings_draw(); return;
		}
		if (!s->n) return;
		if (k == K_HASH && id == SET_TZ) s->v = TZ_CUSTOM;	// 1.5 (GitHub #75): #: straight to the UTC offset (typed, or Up Dn)
		else if (id == SET_TRIM) trim_set(k == K_HASH ? 0 : trim_tenths() + (k == K_P1 ? -1 : 1));	// 1.5 (#67): 0.1 ppm a press
		else if (k == K_HASH) s->v = 0;			// #: off / the first value
		else s->v = (uint8_t)((s->v + (k == K_P1 ? s->n - 1 : 1)) % s->n);
		settings_apply(id);
		if (screen != S_SETTINGS) return;		// (a new PIN: its own screen)
		if (id == SET_TONE && s->v) { settings[SET_DCS].v = 0; settings_apply(SET_DCS); }	// one tone kind at a time
		if (id == SET_DCS && s->v) { settings[SET_TONE].v = 0; }
		if (id == SET_TONE || id == SET_DCS) { set_row_id(SET_TONE); set_row_id(SET_DCS); }
		if (id == SET_RTONE && s->v) { settings[SET_RDCS].v = 0; settings_apply(SET_RDCS); }
		if (id == SET_RDCS && s->v) { settings[SET_RTONE].v = 0; }
		if (id == SET_RTONE || id == SET_RDCS) { set_row_id(SET_RTONE); set_row_id(SET_RDCS); }
		set_row(set_i);
		if (id == SET_TZ && gps.tod_ok) local_time();	// 1.5 (GitHub #75): the clock in the new zone at once, not at the next minute
		if (id == SET_HOURS || id == SET_TZ || id == SET_GPS) status_bar();
		return;
	}
	if (set_i < set_top || set_i >= set_top + ROWS) {
		set_top = set_i < set_top ? set_i : set_i - ROWS + 1;
		settings_draw();
		return;
	}
	set_row(old);
	set_row(set_i);
	if (set_grp >= 0 && (set_id(old) == SET_TZ || set_id(set_i) == SET_TZ || set_id(old) == SET_TRIM || set_id(set_i) == SET_TRIM || set_id(old) == SET_VOX || set_id(set_i) == SET_VOX)) set_hint();
}

static void about_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(70, 40, 80, 80, 22, C_BLUE, C_BG);
	gfx_icon(95, 65, icons[IC_RADIO], ICON_SIZE, C_WHITE, C_BLUE);
	gfx_text_c(&f_big, SAFE_W / 2, 132, "WaveX", C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 162, "for the Baofeng DM-32", C_DIM, C_BG);
	gfx_text_c(&f_med, SAFE_W / 2, 192, "Version " VERSION, C_TEXT, C_BG);
	gfx_text_c(&f_small, SAFE_W / 2, 218, "wavexradio.com", C_CYAN, C_BG);
	{	// 1.2: the radio ID (from its factory calibration), to match backup files to radios (GitHub #27)
		char t[80], *p = put_s(t, "Radio ID ");
		uint32_t id = cal_radio_id();
		if (id) { for (int i = 7; i >= 0; i--) *p++ = "0123456789ABCDEF"[(id >> (4 * i)) & 15]; *p = 0; } else put_s(p, "-");
		gfx_text_c(&f_small, SAFE_W / 2, 236, t, C_DIM, C_BG);
	}
	{	// EA7JRS: the processor, its clock and its ID words
		static const char hx[] = "0123456789ABCDEF";
		uint32_t w[4]; char t[64], *p = put_s(t, "CPU");
		board_cpuid(w);
		if (board_sys_mhz) { p = put_s(p, " "); p = put_u(p, board_sys_mhz, 1, ' '); put_s(p, " MHz"); }
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, t, C_DIM, C_BG);
		for (int l = 0; l < 2; l++) {
			p = t;
			for (int i = 2 * l; i < 2 * l + 2; i++) { if (i & 1) *p++ = ' '; for (int k = 28; k >= 0; k -= 4) *p++ = hx[(w[i] >> k) & 15]; }
			*p = 0;
			gfx_text_c(&f_tiny, SAFE_W / 2, 267 + 13 * l, t, C_DIM, C_BG);
		}
	}
	gfx_text_c(&f_small, SAFE_W / 2, 292, "Back: Settings", C_DIM, C_BG);
}

// ---- dispatch ----
void ui_init(void)
{
	memset(&rv, 0, sizeof rv);
	rv.ts = 1; rv.cc = 1; rv.tg = 91; strcpy(rv.tg_name, "WORLDWIDE");
	settings_restore();
	ui_crypt_apply();
	sats_init();
	fm_khz = saved.fm_khz >= 65000 && saved.fm_khz <= 108000 ? saved.fm_khz : 100000;
	{ uint32_t sys[4]; int n = 0;			// P25 trunking: the systems to scan
	  for (int i = 0; i < 4; i++) { uint32_t h = 0; for (int b = 0; b < 4; b++) h = h << 8 | saved.x[4 + 4 * i + b]; if (h) sys[n++] = h; }
	  radio_trunk_systems(sys, n); }
	if (saved.v[0] != 0xFF && (saved.v[20] | saved.v[21] | saved.v[22] | saved.v[23]))	// P25 transmit: NAC, talk group
		radio_set_p25((uint16_t)(saved.v[20] << 8 | saved.v[21]), (uint16_t)(saved.v[22] << 8 | saved.v[23]));
	dual_b = saved.b_idx < 40 ? saved.b_idx : 11;
	radio_set_b(zone_chan(0, dual_b)->rx, zone_chan(0, dual_b)->name, zone_chan(0, dual_b)->am == 1);
	side_show_other();	// 1.1.2: the other side (A/B) on the home card
	rv.battery = 0; rv.battery_raw = -1; rv.hour = 12; rv.minute = 0;
	screen = S_HOME;
	app_i = 0;
	if (settings[SET_PIN].v && saved.x[200] == 0xA5) { screen = S_PIN; pin_new = 0; pin_n = 0; }	// the power-on PIN first
}

void ui_refresh(void) { if (screen == S_HOME) home_draw(); else ui_redraw(); }
void ui_redraw(void)
{
	switch (screen) {
	case S_HOME: home_draw(); break;
	case S_APPS: apps_draw(); break;
	case S_SETTINGS: settings_draw(); break;
	case S_ABOUT: about_draw(); break;
	case S_APP: app_draw(); break;
	case S_PIN: pin_draw(); break;
	case S_PC: pc_draw(0, 0); break;
	}
}

static void fm_toggle(void);
static void scope_off_for_tx(void);
static void home_live(void);
// PTT latch (Settings): one press starts, the next stops; only with a TX limit set, so it never talks for ever
static int latch_on(void) { return settings[SET_LATCH].v && settings[SET_TOT].v; }
void ui_ptt(int down)
{
	if (down) radio_wake();
	if (screen == S_PIN && !pin_new) return;		// locked until the PIN
	if (latch_on()) { if (!down) return; down = !rv.tx; }
	if (down) {
		if (fm_on) fm_toggle();		// broadcast FM pauses for a transmission
		scope_off_for_tx();
		if (!radio_ptt(1)) { toast(radio_tx_why()); return; }
	} else {
		if (!rv.tx) return;
		radio_ptt(0);
	}
	if (screen == S_HOME) { home_live(); }
	else if (down && !(screen == S_APP && (app_id == A_CALL || app_id == A_DMRCHK))) toast("Transmitting");
}
// 1.3: the first time a signal shows up muted by the tone or code on a frequency: what that is and how to hear it
static void blocked_note(void)
{
	static uint32_t told_hz;
	if (!rv.blocked || rv.scan || screen != S_HOME || told_hz == rv.hz || toast_ms) return;
	told_hz = rv.hz;
	char t[80], *p = put_s(t, radio_tone() & 0x8000 ? "Muted: signal without code " : "Muted: signal without tone ");
	p = put_tone(p, radio_tone());
	put_s(p, "\nHold * to hear it");
	toast(t);
}
static void home_live(void) { home_name(); home_freq(); home_pills(); home_meter(); home_info(); blocked_note(); }

// ---- which mode a signal is (after Hunt finds it): each digital mode tried for 0.8 s while the signal is on, the
// first whose frames are found is kept; none: FM ----
static const uint8_t det_modes[] = { 1, 3, 2, 6, 7, 8, 4 };	// Settings' Mode values: DMR, P25, NXDN, YSF, M17, D-STAR, NXDN96
static int det_i = -1; static uint32_t det_ms, det_proof0, det_bursts;
// 1.4 (GitHub uv32 #115): frames that passed their own check (an NID, a CRC, the FEC), not syncs: two syncs in 0.8 s
// were the test, and noise finds NXDN's short one that often, so Hunt landed on NXDN on an empty frequency
static uint32_t det_proof(int m)
{
	switch (m) {
	case 3: return p25.ldus;				// P25: LDUs whose NID decoded
	case 2: case 4: return nxdn.ids + nxdn.voice;		// NXDN: a VCALL (CRC) and the voice of a proven call
	case 6: return ysf.frames - ysf.bad;			// YSF: frames whose FICH passed its CRC
	case 7: return m17.lsf_ok * 2 + m17.voice / 8;		// M17: the LSF (CRC) or a run of voice (0.8 s holds 40)
	case 8: return dstar.headers * 2 + dstar.voice / 4;	// D-STAR: a header (FCS) or a run of voice (0.8 s holds 40)
	default: return 0;
	}
}
static void detect_try(void)
{
	settings[SET_MODE].v = det_modes[det_i]; settings_apply(SET_MODE);
	det_ms = 0; det_proof0 = det_proof(det_modes[det_i]); det_bursts = dmr_stats.bursts;
	if (screen == S_HOME) home_live();
}
static void detect_start(void) { det_i = 0; toast("Finding the mode..."); detect_try(); }
static void detect_tick(uint32_t ms)
{
	if (det_i < 0) return;
	uint32_t pr = det_proof(det_modes[det_i]);
	if (pr < det_proof0) det_proof0 = pr;		// the decoder started over after the mode change: its counts from 0
	if ((det_ms += ms) < 800) return;
	int got = det_modes[det_i] == 1 ? dmr_stats.bursts - det_bursts >= 4 || dmr_call.active : pr - det_proof0 >= 2;
	if (got) { char t[80], *p = put_s(t, "Found: "); put_s(p, v_mode[det_modes[det_i]]); toast(t); det_i = -1; return; }
	if (++det_i < (int)sizeof det_modes) { detect_try(); return; }
	det_i = -1; settings[SET_MODE].v = 0; settings_apply(SET_MODE); if (screen == S_HOME) home_live(); toast("No digital mode found: FM");
}

// 1.3: a frequency typed or jumped to, and the VFO entered from a channel, start clean: no offset, tone or code left
// over from the last repeater or satellite. They stayed on before: a typed 462.5625 was sent 5 MHz up, and a leftover
// tone kept the speaker shut on every frequency after it. What is set after arriving stays until the next jump
// (Up / Down keep it). A message says so when something was turned off.
static int vfo_clean(void)		// what was on: 1 an offset, 2 a tone or code
{
	int was = radio_vfo_extras();
	static const uint8_t rows[] = { SET_OFFS, SET_TONE, SET_DCS, SET_RTONE, SET_RDCS };
	for (unsigned i = 0; i < sizeof rows; i++) if (settings[rows[i]].v) { settings[rows[i]].v = 0; settings_apply(rows[i]); }
	radio_set_offset(0); radio_set_tone(0); radio_set_rtone(0);	// (a satellite's split and tone are not in the rows)
	return was;
}
static void vfo_clean_note(int was)	// said once the screen is drawn
{
	if (was) toast(was == 3 ? "Offset and tone turned off" : was == 1 ? "Offset turned off" : "Tone turned off");
}
#ifdef WAVEX_NORPT
void ui_clean_start(void)	// a personal build kept clean (radio.c): the VFO's offset, tone and code off, no automatic offset
{
	vfo_clean();
	settings[SET_AUTOOFS].v = 0; settings_apply(SET_AUTOOFS);
}
#endif
static void entry_done(void)
{
	uint32_t v = 0; int n = 0;
	for (; entry[n]; n++) v = v * 10 + (uint32_t)(entry[n] - '0');
	for (int i = n; i < 7; i++) v *= 10;		// 146 -> 146.0000, 14652 -> 146.5200
	uint32_t hz = entry_big ? v * 1000 : v * 100;	// (1296 -> 1296.000)
	entry[0] = 0; entry_big = 0;
	if (hz >= 16000000 && hz <= rf_rx_max()) {
		int was = vfo_clean(), o = 0;
		radio_vfo(hz);
		if (settings[SET_AUTOOFS].v) {		// the usual repeater split for where it is (US band plan)
			if ((hz >= 145100000 && hz < 145500000) || (hz >= 146610000 && hz < 147000000)) o = 2;	// -600k
			else if (hz >= 147000000 && hz < 147400000) o = 1;	// +600k
			else if (hz >= 442000000 && hz < 445000000) o = 3;	// +5M
			settings[SET_OFFS].v = (uint8_t)o; settings_apply(SET_OFFS);
			if (o) toast(v_offs[o]);
		}
		if (!o) vfo_clean_note(was);
	}
	else toast("Out of range");
	home_live();
}

// 1.1.3: a channel number typed in channel mode: it goes as soon as another digit couldn't make a channel of this zone
static int chn_value(void) { int v = 0; for (int i = 0; chn_entry[i]; i++) v = v * 10 + chn_entry[i] - '0'; return v; }
static int chn_full(void) { return (int)strlen(chn_entry) >= 4 || chn_value() * 10 > zone_len(radio_zone()); }
static void chn_done(void)
{
	int v = chn_value(), z = radio_zone();
	chn_entry[0] = 0;
	if (v >= 1 && v <= zone_len(z)) radio_select(z, v - 1);
	else { char t[80], *p = put_s(t, "No channel "); put_u(p, (uint32_t)v, 1, ' '); toast(t); }
	home_live();
}
static void home_key(int k)
{
	if (chn_entry[0]) {		// 1.1.3: typing a channel number
		int n = (int)strlen(chn_entry);
		if (k >= K_0 && k <= K_9 && n < 4) { chn_entry[n] = (char)('0' + k - K_0); chn_entry[n + 1] = 0; if (chn_full()) chn_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) chn_done();
		else if (k == K_BACK) { chn_entry[n - 1] = 0; home_freq(); }
		else if (k == K_STAR) { strcpy(entry, chn_entry); chn_entry[0] = 0; home_freq(); }	// a frequency instead
		return;
	}
	if (entry[0]) {			// typing a frequency
		int n = (int)strlen(entry);
		if (k >= K_0 && k <= K_9 && n < 7) { entry[n] = (char)('0' + k - K_0); entry[n + 1] = 0; if (n + 1 == 7) entry_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) entry_done();
		else if (k == K_BACK) { entry[n - 1] = 0; if (!entry[0]) entry_big = 0; home_freq(); }
		else if (k == K_STAR && rf_rx_max() > 1000000000u && n <= 4) { entry_big = !entry_big; home_freq(); }	// 1000 MHz and up
		return;
	}
	switch (k) {
	case K_OK: screen = S_APPS; apps_draw(); return;
	case K_UP: case K_DOWN:
		if (rv.scan) { radio_scan_skip(k == K_UP ? 1 : -1); home_live(); return; }	// scanning: on to the next, this way
		{ int z0 = radio_zone(), v0 = radio_is_vfo();
		  radio_step(k == K_UP ? 1 : -1);
		  home_live();
		  if (!v0 && radio_zone() != z0) ch_note(); }	// 1.3: channel mode went on into the next ticked zone
		return;
	case K_P1: case K_P2:
		rv.sq = (uint8_t)(k == K_P2 ? (rv.sq < 9 ? rv.sq + 1 : 9) : (rv.sq ? rv.sq - 1 : 0));
		settings[SET_SQ].v = rv.sq; settings_apply(SET_SQ);	// 1.1.3: kept across power-off (it wasn't)
		home_pills();
		if (radio_sq_now() != rv.sq) toast("This channel has its own squelch");	// 1.1.3: per-channel squelch wins
		return;
	case K_HASH: radio_scan(!radio_scanning()); home_live(); return;	// # scans (the SCAN pill shows it), as on the UV-32
	case K_STAR:
		if (rv.scan) {		// *: this one out until power-off; * again within 3 s: for good (1.3)
			if (skip_ms < 3000) { skip_ms = 999999; toast(radio_scan_skip_last() ? "Left out of scans for good" : "Skipped until off only"); return; }
			skip_ms = 0;
			radio_scan_lockout(); home_live(); toast("Skipped. * again: for good");
			return;
		}
		star_wait = 1; star_fired = 0; return;		// * : A/B on release, monitor when held (star_tick)
	case K_SK1: mode_button(); return;
	case K_SK2:			// DMR, after a group call: talk back to that talk group (else the FM radio)
		if (rv.mode == 1 && dmr_call.dst && dmr_call.group && radio_is_vfo()) {
			int ts = dmr_call.ts ? dmr_call.ts : settings[SET_TS].v + 1;
			radio_set_dmr(1, settings[SET_CC].v, ts, dmr_call.dst);
			char t[80], *p = put_s(t, "Talking to TG "); put_u(p, dmr_call.dst, 1, ' '); toast(t); home_live(); return;
		}
		sk2_action(); return;
	case K_SK1 + 100: return;
	}
	if (k >= K_0 && k <= K_9) {
		if (rv.scan) radio_scan(0);
		if (!radio_is_vfo() && zone_len(radio_zone()) > 1) {	// 1.1.3: channel mode: a channel number (* turns it into MHz)
			chn_entry[0] = (char)('0' + k - K_0); chn_entry[1] = 0;
			if (chn_full()) chn_done(); else home_freq();
			return;
		}
		entry[0] = (char)('0' + k - K_0); entry[1] = 0; home_freq();
	}
}

static uint32_t burst_ms;
// The channel knob: Up / Down everywhere (the next channel, the VFO by its step, a list's row, a setting), except
// the FM radio, where it tunes 0.1 MHz a click as P1 / P2 do
void ui_knob(int dir)
{
	if (screen == S_APP && app_id == A_FM) ui_key(dir > 0 ? K_P2 : K_P1);
	else if (screen == S_APP && app_id == A_SCOPE) ui_key(dir > 0 ? K_HASH : K_STAR);	// the scope's marker
	else ui_key(dir > 0 ? K_UP : K_DOWN);
}

// ---- the power-on PIN: four digits, asked at power-on (Settings > Power-on PIN; set when it is switched on).
// Forgotten: the PC page's "Reset settings" clears it ----
static void pin_draw(void)
{
	gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG);
	status_bar();
	gfx_round(80, 50, 60, 60, 16, C_BLUE, C_BG);
	gfx_icon(95, 65, icons[IC_TOOLS], ICON_SIZE, C_WHITE, C_BLUE);
	gfx_text_c(&f_med, SAFE_W / 2, 124, pin_new == 1 ? "Choose a 4-digit PIN" : pin_new == 2 ? "Type it again" : "Enter your PIN", C_TEXT, C_BG);
	for (int i = 0; i < 4; i++) gfx_round(56 + i * 30, 170, 18, 18, 9, i < pin_n ? C_TEXT : C_SEP, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 270, pin_new ? "Back: cancel" : "Back: delete a digit", C_DIM, C_BG);
}
static void pin_key(int k)
{
	if (k == K_BACK) {
		if (pin_n) pin_n--;
		else if (pin_new) { settings[SET_PIN].v = 0; *slot(SET_PIN) = 0; settings_dirty(); screen = S_SETTINGS; settings_draw(); return; }
		pin_draw(); return;
	}
	if (k < K_0 || k > K_9 || pin_n >= 4) return;
	pin_try[pin_n++] = (char)('0' + k - K_0);
	pin_draw();
	if (pin_n < 4) return;
	pin_try[4] = 0; pin_n = 0;
	if (pin_new == 1) { memcpy(pin_first, pin_try, 5); pin_new = 2; pin_draw(); return; }
	if (pin_new == 2) {
		if (memcmp(pin_first, pin_try, 4)) { pin_new = 1; pin_draw(); toast("They didn't match: again"); return; }
		saved.x[200] = 0xA5; memcpy(&saved.x[201], pin_try, 4); *slot(SET_PIN) = 1; settings_dirty();
		pin_new = 0; screen = S_SETTINGS; settings_draw(); toast("PIN set"); return;
	}
	if (!memcmp(&saved.x[201], pin_try, 4)) { screen = S_HOME; home_draw(); return; }
	pin_draw(); toast("Wrong PIN");
}

// 1.3: what a crash shows (board.c's trap calls it, the interrupts off): which exception and where, for a report.
// Nothing of the interface's state is used: the colours and places are fixed.
void ui_crash_screen(uint32_t vec, uint32_t pc)
{
	static const char hx[] = "0123456789ABCDEF";
	const color_t bk = RGB(0, 0, 0), dim = RGB(170, 180, 190);
	char t[80], *p;
	gfx_fill(0, 0, 240, 320, bk);
	gfx_text_c(&f_med, SAFE_W / 2, 56, "WaveX stopped", RGB(255, 69, 58), bk);
	p = put_s(t, "Error "); p = put_u(p, vec, 1, ' '); p = put_s(p, " at ");
	for (int i = 28; i >= 0; i -= 4) *p++ = hx[(pc >> i) & 15];
	*p = 0;
	gfx_text_c(&f_small, SAFE_W / 2, 104, t, RGB(255, 255, 255), bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 130, "WaveX " WAVEX_VERSION, dim, bk);
	gfx_text_c(&f_small, SAFE_W / 2, 170, "Turn the radio off", RGB(255, 255, 255), bk);
	gfx_text_c(&f_small, SAFE_W / 2, 192, "and on again", RGB(255, 255, 255), bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 240, "A photo of this screen helps", dim, bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 257, "us fix it: wavexradio.com", dim, bk);
}

void ui_key(int k)
{
	idle_key_ms = 0; led_emerg_rx = 0;
	radio_wake();
	if (screen == S_PIN) { pin_key(k); return; }
	if (screen == S_PC) { if (pc_fin) pc_leave(); return; }	// 1.3.1: a key while the PC works does nothing; after, back
	ui_key2(k);
	if (theme_redraw) { theme_redraw = 0; ui_redraw(); }
}
static void ui_key2(int k)
{
	if (rv.tx) {				// while transmitting: SK1 sends a 1750 Hz burst (repeater access)
		// 1.5 (video: talking hands-free in a call, P2 started it and nothing stopped it but the power knob): the
		// Call app keeps its keys while it transmits: P2 back to listening, P1 mute, Back / OK end the call
		if (screen == S_APP && app_id == A_CALL && (k == K_P1 || k == K_P2 || k == K_BACK || k == K_OK)) { call_key(k); return; }
		if (k == K_SK1) { radio_burst(1); burst_ms = 1000; toast("1750 Hz"); }
		else if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) {	// FM: the key's DTMF digit on the air
			char ch = k == K_STAR ? '*' : k == K_HASH ? '#' : (char)('0' + k - K_0);
			if (radio_dtmf(ch)) { char t[8] = "DTMF  "; t[5] = ch; toast(t); }
		}
		return;
	}
	if (key_lock) {				// 1.5: a key whose hold job is Key lock unlocks too, held again
		int ls = long_setting(k);
		if (ls >= 0 && settings[ls].v == 10 && keys11_key(k)) return;
		if (k != K_BACK) toast(ls >= 0 && settings[ls].v == 10 ? "Hold it to unlock" : "Hold Back to unlock");
		return;
	}
	if (keys11_key(k)) return;
	switch (screen) {
	case S_HOME: home_key(k); break;
	case S_APPS: apps_key(k); break;
	case S_SETTINGS: settings_key(k); break;
	case S_ABOUT: if (k == K_BACK) { screen = S_SETTINGS; settings_draw(); } break;
	case S_APP: app_key(k); break;
	}
}

// Local time and date from the GPS: UTC plus the zone, plus an hour in daylight saving
static int32_t days_from_civil(int y, int m, int d)	// days since 1 Jan 2000
{
	y -= m <= 2;
	int era = y / 400, yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 730425;
}
static void civil_from_days(int32_t z, int *y, int *m, int *d)
{
	z += 730425;
	int era = z / 146097, doe = z - era * 146097;
	int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}
static int32_t nth_sunday(int y, int m, int n)		// n = 1..4, or 5 for the last Sunday
{
	int32_t first = days_from_civil(y, m, 1);
	int dow = (int)((first + 6) % 7);		// 1 Jan 2000 was a Saturday: 0 = Sunday
	int32_t sun = first + (7 - dow) % 7;
	if (n < 5) return sun + 7 * (n - 1);
	int32_t next = days_from_civil(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1);
	while (sun + 7 < next) sun += 7;
	return sun;
}
// Daylight saving in zone z at a UTC time (minutes since 2000), by itself, to turn a typed local time into UTC too
static int dst_at(int z, int y, int32_t utc)
{
	int dst = 0;
	if (tz_dst[z] == 1) {		// US: 2:00 local, 2nd Sunday of March to 1st Sunday of November
		int32_t on = nth_sunday(y, 3, 2) * 1440 + 120 - tz_min[z];
		int32_t off = nth_sunday(y, 11, 1) * 1440 + 60 - tz_min[z];
		dst = utc >= on && utc < off;
	} else if (tz_dst[z] == 2) {	// Europe: 1:00 UTC, last Sunday of March to last Sunday of October
		dst = utc >= nth_sunday(y, 3, 5) * 1440 + 60 && utc < nth_sunday(y, 10, 5) * 1440 + 60;
	} else if (tz_dst[z] == 3) {	// 1.1.3 Australia: 2:00 standard time, 1st Sunday of October to 1st Sunday of April
		dst = utc >= nth_sunday(y, 10, 1) * 1440 + 120 - tz_min[z] || utc < nth_sunday(y, 4, 1) * 1440 + 120 - tz_min[z];
	} else if (tz_dst[z] == 4) {	// 1.1.3 New Zealand: 2:00 standard time, last Sunday of September to 1st Sunday of April
		dst = utc >= nth_sunday(y, 9, 5) * 1440 + 120 - tz_min[z] || utc < nth_sunday(y, 4, 1) * 1440 + 120 - tz_min[z];
	}
	return dst;
}
// The clock is the GPS's time, running by itself (gps.c), or one from APRS or typed. With no date (a time of
// day from APRS) the date last known (1.5: saved.x[43..44], year 7 bits, month 4, day 5) says whether it is summer time, and no date is shown.
static void local_time(void)
{
	int z = settings[SET_TZ].v, dated = gps.have_time;
	int yy = gps.year, mo = gps.month, dd = gps.day;
	if (dated && ((int)xbits(43, 11, 5) != dd || (int)xbits(43, 7, 4) != mo || (int)xbits(43, 0, 7) != yy)) { xbits_set(43, 0, 7, (uint32_t)yy); xbits_set(43, 7, 4, (uint32_t)mo); xbits_set(43, 11, 5, (uint32_t)dd); settings_dirty(); }
	if (!dated) { yy = (int)xbits(43, 0, 7); mo = (int)xbits(43, 7, 4); dd = (int)xbits(43, 11, 5); }
	int known = yy >= 24 && mo >= 1 && mo <= 12 && dd >= 1;		// (a date to go by, at least for the season)
	int y = 2000 + (known ? yy : 26);
	int32_t day = days_from_civil(y, known ? mo : 1, known ? dd : 1);
	int32_t utc = day * 1440 + gps.hour * 60 + gps.minute;	// minutes since 2000, UTC
	if (z >= NTZ) z = 8;
	int dst = known ? dst_at(z, y, utc) : 0;
	int32_t loc = utc + tz_off(z) + dst * 60;
	int32_t ld = loc >= 0 ? loc / 1440 : (loc - 1439) / 1440;
	int32_t mins = loc - ld * 1440;
	int ly, lm, ldd;
	civil_from_days(ld, &ly, &lm, &ldd);
	rv.hour = (uint8_t)(mins / 60);
	rv.minute = (uint8_t)(mins % 60);
	if (dated) { lt_day = (uint8_t)ldd; lt_month = (uint8_t)lm; lt_year = (uint8_t)(ly - 2000); } else lt_day = 0;	// (no date to show)
	lt_dst = (uint8_t)dst;
}

// A new text with the Text app closed: an iPhone-style banner across the top, as the UV-32 shows it (the
// Messages icon, MESSAGES, "now", the sender and the text); it goes after five seconds (the toast's redraw)
static void text_banner(const char *msg, int from)
{
	const color_t bg = C_GROUP;
	char t[80], *p;
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_round(12, 10, 26, 26, 7, C_GREEN, bg);
	gfx_icon(15, 13, icons_small[IC_CHAT], ICON_SMALL, C_WHITE, C_GREEN);
	gfx_text(&f_tiny, 46, 15, "MESSAGES", C_DIM, bg);
	gfx_text_r(&f_tiny, SAFE_W - 14, 15, "now", C_DIM, bg);
	p = put_s(t, "From "); put_u(p, (uint32_t)from, 1, ' ');
	gfx_text(&f_small, 14, 36, t, C_TEXT, bg);
	text_fit(&f_small, 14, 55, msg, C_DIM, bg, SAFE_W - 14);
	toast_ms = 5000;
	chime();
}

void ui_demo_banner(void) { text_banner("HI FROM THE UV-32, HOW ARE YOU DOING TODAY", 167); }	// the simulator's picture

void ui_tick(uint32_t ms)
{
	pc_tick();
	if (settings[SET_THEME].v == 10) { static int was_up = -1; static uint16_t t; if (++t >= 3000 || was_up < 0) { t = 0; int d = sun_up(); if (d != was_up) { was_up = d; gfx_theme(d ? 9 : 10); ui_redraw(); } } }	// APRS+ auto: every 30 s
	if (settings[SET_THEME].v == 8) { static int was_day = -1; int d = rv.hour >= 7 && rv.hour < 19; if (d != was_day) { was_day = d; gfx_theme(d ? 3 : 0); ui_redraw(); } }	// Auto theme
	{ static uint32_t up_ms; if (up_ms < 2000 && (up_ms += ms) >= 2000 && settings[SET_SCANBOOT].v && !radio_scanning() && screen == S_HOME) { radio_scan(1); home_live(); } }	// Scan at start
	static uint32_t sec_acc, redraw_acc;
	static uint8_t last_minute = 255, last_fix = 255, last_batt = 255;
	tx_tap_ms += ms;
	if (nument_want && screen == S_SETTINGS) { int w = nument_want; nument_want = 0; nument_open(w); }
	{ static uint8_t once; if (!once) { once = 1; if (saved.x[136] == 1) radio_dual(1); } }	// 1.3: dual watch as it was at power-off
	keys11_tick(ms); star_tick(ms); gw_tick(ms); ssdv_tick(); mt_ms += ms; del_ms += ms; tr_clear_ms += ms; if (skip_ms < 999999) skip_ms += ms;
	wx_same_tick(ms); wxalert_tick(ms); sleep11_tick(ms); pass_alarm_tick(ms);
	dmrchk_track(ms);
	if (screen == S_APP && app_id == A_DMRCHK && !toast_ms && (dck_acc += ms) >= 250) { dck_acc = 0; dmrchk_draw(0); }
	{ static uint32_t fc_t, vr_t; if (screen == S_APP && app_id == A_FCOUNT && (fc_t += ms) >= 250) { fc_t = 0; fcount_draw(0); }
	  if (screen == S_APP && app_id == A_VOR && (vr_t += ms) >= 300) { vr_t = 0; vor_draw(0); }
	  { static uint32_t tk_t, tk_n; if (screen == S_APP && app_id == A_TRACKAPP && !toast_ms && (tk_t += ms) >= 1000) { tk_t = 0; if (track_points() != tk_n) { tk_n = track_points(); trackapp_draw(); } } } }
	// 1.1.2: unlocking works on every screen (auto-lock can lock in a menu, where only Home took the hold: issue #54)
	if (raw_key == K_BACK && (screen == S_HOME || key_lock) && !lock_fired && (raw_ms += ms) >= 1500) {
		lock_fired = 1; key_lock = !key_lock;
		status_bar(); toast(key_lock ? "Keys locked" : "Keys unlocked");
	}
	if (screen == S_APP && app_id == A_GAME) games_tick(ms);
	if (screen == S_APP && app_id == A_TONE) tone_tick(ms); else radio_tone_find(0);	// (the finder only while its app is up)
	{ static uint32_t sm_t, wp_t; if (screen == S_APP && app_id == A_SMETER && (sm_t += ms) >= 100) { sm_t = 0; smeter_draw(0); }
	  if (screen == S_APP && app_id == A_WAYPT && (wp_t += ms) >= 2000 && !toast_ms) { wp_t = 0; waypt_draw(0); }
	  if (screen == S_APP && app_id == A_WIRESX && (ysf.wx_seq != wx_seen || ysf.wx_list_seq != wx_list_seen)) {	// a reply landed (more rooms): stop showing "Loading more..."
		if (wx_fetching && ysf.wx_list_seq != wx_list_seen && ysf.wx_nrooms <= wx_fetch_base) wx_list_full = 1;	// the "more" page added no new rooms: node is repeating its list, so stop offering "more"
		wx_fetching = 0; wiresx_draw(0);
	  }
	  if (screen == S_APP && app_id == A_WIRESX && wx_view == 1 && !ysf.wx_nrooms && !wx_timedout && ysf.wx_list_seq == wx_req_seq && (wx_load_ms += ms) >= 6000) { wx_timedout = 1; wiresx_draw(0); }
	  if (screen == S_APP && app_id == A_WIRESX && wx_fetching && (wx_fetch_ms += ms) >= 6000) { wx_fetching = 0; wx_list_full = 1; wiresx_draw(0); toast("No more rooms received"); }	// the P2 page never arrived: treat as the end of the list and stop offering "more" (the node's grand total is unreliable, so a timed-out page is our only end signal)
	  if (screen == S_APP && app_id == A_WIRESX && wx_connecting) {		// a connect is pending: resolve "Connecting..." to the real outcome
		wx_conn_ms += ms;
		if (ysf.wx_stat_seq != wx_conn_seq && ysf.wx_status == 3) { wx_connecting = 0; wiresx_draw(0); }	// a fresh status reply reports Linked: show the room (wx_stat_seq survives the connect TX's decoder reset, unlike wx_seq)
		else if (!wx_conn_polled && wx_conn_ms >= 2500) { if (radio_ysf_wx(1, 0)) wx_conn_polled = 1; }	// ask once how the connect went
		else if (wx_conn_ms >= 10000) { wx_connecting = 0; wiresx_draw(0); }				// gave up waiting: fall back to the node's actual status
	  }
	  if (screen == S_APP && app_id == A_NET && !toast_ms && (net_hits() != net_seen || net_up() != net_was)) net_draw(0); }
	call_tick(ms);
	if (rf_atten_on() && !(screen == S_APP && app_id == A_HUNT)) { rf_atten(0); radio_retune(); }	// 1.5: Hunt's attenuator, Hunt's alone
	{	// End beep: a short tone when a signal heard for a second or more ends; and a warning 10 s before the TX limit
		static uint32_t rx_ms; static int warned;
		if (rv.rx && !rv.tx) rx_ms += ms;
		else { if (rx_ms >= 1000 && !rv.tx && settings[SET_ENDBEEP].v) { beep_tone(1200, 70); beep_done(); } rx_ms = 0; }
		uint32_t lim = tot_s[settings[SET_TOT].v];
		if (!rv.tx) warned = 0;
		else if (lim && !warned && radio_tx_seconds() + 10 >= lim) { warned = 1; toast("TX limit in 10 s"); }
	}
	{ static uint32_t off_seq; if (dmr_offer_seq != off_seq) { off_seq = dmr_offer_seq; if (dmr_offer[0]) { char w[80], *q = put_s(w, "Channel shared: "); for (int i = 0; i < 14 && dmr_offer[i] && dmr_offer[i] != '|'; i++) *q++ = dmr_offer[i]; *q = 0; toast(w); chime(); } } }
	{	// Share position: 1 s after a DMR transmission ends, at most every 2 minutes
		static int was_tx; static uint32_t wait_ms, since_ms = 120000;
		if (since_ms < 120000) since_ms += ms;
		if (rv.tx) { was_tx = rv.mode == 1; wait_ms = 0; }
		else if (was_tx && (wait_ms += ms) >= 1000) {
			was_tx = 0;
			if (settings[SET_SHAREPOS].v && since_ms >= 120000 && radio_share_position()) since_ms = 0;
		}
	}
	if (fm_on && screen == S_APP && app_id == A_FM && !fm_n && !fm_list) {	// RDS every 10 ms: no group missed (11 a second)
		const char *ps, *rt; static uint32_t rc; int nw = bcast_rds(&ps, &rt);
		rc += ms;
		if (nw || (rc >= 1000 && !ps[0])) { rc = 0; fm_draw_rds(); }	// 1.5: with no name yet, the count once a second
	}
	detect_tick(ms);
	{	// Auto lock (Settings): the keys lock after this long without a key (PTT still works)
		static const uint32_t al[] = { 0, 60000, 120000, 300000, 600000 };
		idle_key_ms += ms;
		uint32_t lim = al[settings[SET_AUTOLOCK].v % 5];
		if (lim && !key_lock && idle_key_ms > lim && screen != S_PIN) { key_lock = 1; if (screen == S_HOME) { status_bar(); toast("Keys locked"); } }
	}
	mo_tap_ms += ms; ch_tap_ms += ms;
	cwb_tick(ms);		// the CW beacon and the fox (cwb.inc)
	{ static uint32_t ca; if (screen == S_APP && app_id == A_MORSE && mo_page && (ca += ms) >= 1000) { ca = 0; cwb_draw(0); } }
	{ static uint32_t ga; if (screen == S_APP && app_id == A_RSSI && (ga += ms) >= (uint32_t)gr_secs[gr_win] * 1000u / GR_W) { ga = 0; graph_draw(0); } }
#ifdef WAVEX_VOX
	{ static uint32_t vm; if (vox_row_on() && (vm += ms) >= 200) { vm = 0; vox_meter_draw(0); } }	// 1.5: the VOX meter
	{ static int vs = -1; int v = radio_vox_on() + (rv.vox ? 2 : 0); if (v != vs) { vs = v; if (screen != S_ABOUT && !toast_ms) status_bar(); } }	// 1.5: VOX in the top bar
#endif
	{	// texts: always while Text is up; on an FM channel or VFO also in the background when Settings > Text alerts is on
		int text_app = screen == S_APP && app_id == A_TEXT;
		int bg = settings[SET_TEXTBG].v && rv.mode == 0 && !rv.am && !rv.scan && !rv.dual && screen != S_APP;
		if (!text_app) radio_text_listen(bg ? 2 : 0);
	}
	if (tm_run) {				// the countdown: at zero the alarm, whatever screen is up
		if (tm_ms <= ms) { tm_ms = 0; tm_run = 0; tm_alarm = 1; toast("Timer done"); if (screen == S_APP && app_id == A_CLOCK) clock_part(0); }
		else {
			tm_ms -= ms;
			static uint32_t td; td += ms;
			if (td >= 250 && screen == S_APP && app_id == A_CLOCK) { td = 0; clock_part(0); }
		}
	}
	if (tm_alarm) {				// blink until a key on the clock (or 30 s)
		static uint32_t ta; ta += ms;
		if (ta % 1000 < ms) { toast("Timer done"); backlight((ta / 1000) & 1); }
		if (ta > 30000) { tm_alarm = 0; ta = 0; backlight(1); }
	}
	if (sw_run) {
		sw_ms += ms;
		if (screen == S_APP && app_id == A_CLOCK) {
			static uint32_t d; d += ms;
			if (d >= 100) { d = 0; clock_part(0); }
		}
	}
	{ static uint32_t rg; if ((rg += ms) >= 1000) { rg = 0; region_update(); } }	// the band plan follows the position
	if (screen == S_APP && app_id == A_SAT) sat_work();	// pass search, bit by bit (sat_ui.inc)
	if (gps.fix) {
		int32_t dla = gps.lat_e5 - saved.last_lat, dlo = gps.lon_e5 - saved.last_lon;
		if (saved.last_lat == 0x7FFFFFFF || dla > 2000 || dla < -2000 || dlo > 3000 || dlo < -3000) {
			saved.last_lat = gps.lat_e5; saved.last_lon = gps.lon_e5; settings_dirty();
		}
	}
	if (burst_ms) { burst_ms = burst_ms > ms ? burst_ms - ms : 0; if (!burst_ms) radio_burst(0); }
	if (rv.tx && screen == S_HOME && !toast_ms) {	// the TX seconds counter
		static uint32_t txd; txd += ms;
		if (txd >= 1000) { txd = 0; home_info(); }
	}
	if (toast_ms) {
		toast_ms = toast_ms > ms ? toast_ms - ms : 0;
		if (!toast_ms) ui_redraw();
	}
	sec_acc += ms;
	if (gps.tod_ok) { local_time(); if (!time_known) { time_known = 1; last_minute = 255; } }	// (any time, not only the GPS's)
	else if (sec_acc >= 60000) { sec_acc -= 60000; if (++rv.minute == 60) { rv.minute = 0; rv.hour = (uint8_t)((rv.hour + 1) % 24); } }
	if (sec_acc >= 60000) sec_acc = 0;
	static uint8_t last_hour = 255;
	if (rv.minute != last_minute || rv.hour != last_hour || rv.battery != last_batt) {	// 1.5: the hour too (a new time zone)
		last_minute = rv.minute; last_hour = rv.hour; last_batt = rv.battery;
		if (screen != S_ABOUT && !toast_ms) status_bar();
		if (screen == S_HOME && !toast_ms) home_gps();
	}
	// the radio: the home card follows the receiver; the live apps follow their data
	static uint32_t live_acc;
	static uint8_t last_level = 255, last_rx = 255;
	live_acc += ms;
	// 1.3: the meter and its line follow the signal while a message is up too (a message is on the bottom card): a newly
	// typed frequency showed the last one's signal until its message had gone
	{ static uint8_t t_lv, t_rx, t_bl;
	  if (toast_ms && screen == S_HOME && !entry[0] && !chn_entry[0] && (rv.level != t_lv || rv.rx != t_rx || rv.blocked != t_bl)) { home_meter(); home_info(); home_name(); }
	  t_lv = rv.level; t_rx = rv.rx; t_bl = rv.blocked; }
	if (live_acc >= 100 && !toast_ms) {
		live_acc = 0;
		{ int m = mic_seg_now(); if (m != mic_seg) { mic_seg = m; if (screen == S_HOME && !entry[0] && !chn_entry[0]) home_meter(); } }	// EA7JRS (#76): the mic, 10 times a second
		if (radio_changed()) {
			if (screen == S_HOME && !entry[0] && !chn_entry[0]) {
				if (rv.level != last_level || rv.rx != last_rx) { home_meter(); home_info(); home_name(); }
				{ static uint32_t dseq; static int droam; int rk = radio_roam_kept();	// (EA7JRS: roaming keeps the TG: the label changes)
				  if (rv.mode == 1 && (rv.src != last_src || rv.tg != last_tg || rv.rx != last_rx || dmr_call.seq != dseq || rk != droam)) { dseq = dmr_call.seq; droam = rk; home_side_b(); } }
				if (strcmp(rv.name, last_name) || rv.hz != last_hz || rv.scan != last_scan || rv.dual != last_dual || rv.mode != last_mode) {
					home_live(); if (rv.dual != last_dual || rv.mode != last_mode) home_side_b();	// 1.4: and the lower card when the mode changes (the air band: AM)
				}
			}
			if (screen == S_APP && app_id == A_SCAN) scan_draw_part(0);
			if (rv.tx != last_tx) {		// a transmission ended by itself (TX limit)
				if (!rv.tx && screen == S_HOME) { home_live(); if (radio_tx_why()[0]) toast(radio_tx_why()); }
				last_tx = rv.tx;
			}
			last_level = rv.level; last_rx = rv.rx; last_src = rv.src; last_tg = rv.tg; strcpy(last_name, rv.name); last_hz = rv.hz;
			last_scan = rv.scan; last_dual = rv.dual; last_mode = rv.mode;
		}
		tap_ms += 100;
		aprs_ui_tick();		// APRS+: stations, messages and the message banner (aprs_ui.inc)
		{	// a page came in (POCSAG or FLEX): light the screen (main.c) and, one tick later, the chime
			static uint32_t seen; int v = settings[SET_PAGEALERT].v;
			if (page_snd && !page_wake) { page_snd = 0; chime(); }
			if (pager_seq != seen) { seen = pager_seq; if (v != 2) { page_wake = 1; page_snd = v == 0; } }
		}
		{ int pn = pocsag_new(); if (pn && !(screen == S_APP && app_id == A_PAGER)) led_unread |= 4; if (pn && screen == S_APP && app_id == A_PAGER && page_view < 0) { list_set(npages, 0, pager_row); pager_draw(); } }
		if (sstv_new() && screen == S_APP && app_id == A_SSTV) sstv_status();
		if (screen == S_APP && app_id == A_SCOPE && scope_pass() != scope_seen) { scope_seen = scope_pass(); scope_sweep(); }
		if (screen == S_APP && app_id == A_HUNT && !hunt_mode) hunt_tick();
		{ static int fx; if (screen == S_APP && app_id == A_HUNT && hunt_mode && ++fx >= 2) { fx = 0; hunt_draw(0); } }
	}
	redraw_acc += ms;
	if (redraw_acc >= 1000) {			// once a second: live screens
		{	// a text came in with Text not open: a banner, as the UV-32 shows it
			static int seen_n = -1;
			if (seen_n < 0) seen_n = wxt.n;
			if (wxt.n < seen_n) seen_n = wxt.n;
			if (wxt.n > seen_n) {
				const wx_msg_t *m = &wxt.log[wxt.n - 1];
				if (m->st == WX_GOT && !(screen == S_APP && app_id == A_TEXT)) {
					text_banner(m->t, m->from); led_unread |= 2;
				}
				seen_n = wxt.n;
			}
		}
		if (screen == S_APP && app_id == A_RADIOCHK) radiochk_draw(0);
		if (screen == S_APP && app_id == A_SAT) sats_refresh();
		p25_track();
		if (screen == S_APP && app_id == A_P25) p25_draw(0);
		{ static uint32_t ts1, ts2; if (screen == S_APP && app_id == A_TEXT && (wxt.seq != ts1 || dmr_msg_seq != ts2)) { ts1 = wxt.seq; ts2 = dmr_msg_seq; text_draw(0); } }
		{ static uint32_t sig_seen; if (screen == S_APP && app_id == A_SIGNALS && an_heard.seq != sig_seen) { sig_seen = an_heard.seq; signals_draw(0); } }
		if (screen == S_HOME && rv.mode == 6 && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t ysig;
			uint32_t s = ysf.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)ysf.dt << 24) ^ ((uint32_t)ysf.dgid << 16);
			if (s != ysig) { ysig = s; home_side_b(); home_info(); }
		}
		if (screen == S_HOME && (rv.mode == 3 || rv.mode == 4) && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t nsig;
			uint32_t s = nxdn.src ^ ((uint32_t)nxdn.dst << 16) ^ nxdn.ids ^ (rv.rx ? 0x80000000u : 0) ^ ((uint32_t)nxdn.ran << 24);
			if (s != nsig) { nsig = s; home_side_b(); }
		}
		if (screen == S_HOME && (rv.mode == 5 || rv.mode == 7 || rv.mode == 8) && !entry[0] && !chn_entry[0] && !toast_ms) {	// dPMR, M17, D-STAR
			static uint32_t osig;
			uint32_t h = 5381;
			const char *ss = rv.mode == 7 ? m17.src : rv.mode == 8 ? dstar.my : "";
			for (; *ss; ss++) h = h * 33 + (uint8_t)*ss;
			if (rv.mode == 8) for (ss = dstar.text; *ss; ss++) h = h * 33 + (uint8_t)*ss;
			uint32_t s2 = h ^ (rv.rx ? 0x80000000u : 0) ^ (rv.mode == 5 ? dpmr.id ^ dpmr.to << 8 : 0) ^ (rv.mode == 7 ? (uint32_t)m17.can << 24 : 0) ^ (uint32_t)rv.mode << 28;
			if (s2 != osig) { osig = s2; home_side_b(); }
		}
		if (screen == S_HOME && rv.mode == 2 && !entry[0] && !chn_entry[0] && !toast_ms) {
			static uint32_t sig;
			uint32_t s = p25.tg ^ (p25.src << 3) ^ ((uint32_t)p25.nac << 20) ^ ((uint32_t)p25.alg << 12) ^ (rv.rx ? 0x80000000u : 0) ^ p25.lc_ok;
			if (s != sig) { sig = s; home_side_b(); }
		}
		if (fm_on) {
			uint32_t khz; int done;
			if (bcast_status(&khz, &fm_rssi, &fm_stereo, &done)) { if (done) fm_khz = khz; }
			if (screen == S_APP && app_id == A_FM) fm_draw_part(0);
		}
		redraw_acc = 0;
		if (screen == S_APP && app_id == A_GPS) gps_draw_part(0);
		if (screen == S_APP && app_id == A_CLOCK && !sw_run) clock_part(0);
		if (gps.fix != last_fix) { last_fix = gps.fix; if (screen == S_HOME && !toast_ms) { home_gps(); status_bar(); } }
		else if (screen == S_HOME && !toast_ms) home_gps();
	}
}
