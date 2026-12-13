// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Tools and the extra tools: a scrolling Tools list; Signal graph, Tone scan, Morse; the repeater helpers
// (reverse, talkaround) as Tools rows. Included by ui.c after the lists.

enum { T_GRAPH, T_TONE, T_REV, T_TALK, T_MORSE, T_SMETER, T_WAYPT, T_DTMF, T_WIRESX, T_GW, T_SSDV, T_NET, T_TRACK, T_FCOUNT, T_VOR, T_FIND, T_REF, T_LIGHT, T_SAVE, T_CLONE, T_CHECK, T_DMRCHK, T_ABOUT, NTOOL };
static const char *const tool_name[NTOOL] = { "Signal graph", "Tone scan", "Reverse", "Talkaround", "Morse",
	"S-meter", "Waypoints", "DTMF dialer", "WIRES-X", "Reflectors", "SSDV images", "Network", "GPS track", "Freq counter", "VOR ident", "Find channel", "Reference", "Flashlight", "Save VFO", "Clone to radio", "Radio check",
	"DMR check", "About WaveX" };
static void tool_row(int i, char *a, char *b)
{
	put_s(a, tool_name[i]);
	if (i == T_REV) put_s(b, radio_repeater_mode_get() == 1 ? "On" : "Off");
	else if (i == T_TALK) put_s(b, radio_repeater_mode_get() == 2 ? "On" : "Off");
	else put_s(b, ">");
}
static void tools_list(void) { list_set(NTOOL, tool_i, tool_row); }
static void tools_draw(void)
{
	char t[80], *p = put_s(t, "Battery ");
	if (rv.battery_mv) { p = put_fix(p, rv.battery_mv / 10, 2); p = put_s(p, " V, "); p = put_u(p, rv.battery, 1, ' '); put_s(p, "%"); }
	else put_s(p, "--");
	list_draw("Tools", t);
}

// ---- Reference: pages of radio facts to look up in the field. Up/Down scroll, P1/P2 page ----
static const char *const ref_title[] = { "Phonetic alphabet", "Q codes", "2 m band (US)", "70 cm band (US)", "GMRS / FRS", "Signal reports", "Weather radio", "Common tones" };
static const char *const ref_text[] = {
	"A Alfa      N November\nB Bravo     O Oscar\nC Charlie   P Papa\nD Delta     Q Quebec\nE Echo      R Romeo\nF Foxtrot   S Sierra\nG Golf      T Tango\nH Hotel     U Uniform\nI India     V Victor\nJ Juliett   W Whiskey\nK Kilo      X X-ray\nL Lima      Y Yankee\nM Mike      Z Zulu",
	"QRM  interference\nQRN  static, noise\nQRO  more power\nQRP  low power\nQRT  stopping\nQRZ  who is calling?\nQSB  signal fading\nQSL  received, confirm\nQSO  a contact\nQSY  change frequency\nQTH  location",
	"144.00-144.10  CW, weak\n144.10-144.30  SSB\n144.39  APRS\n145.10-145.50  rpt, -600k\n145.80  ISS, satellites\n146.52  national simplex\n146.61-147.00  rpt, -600k\n147.00-147.39  rpt, +600k\nSimplex: 146.40-146.58",
	"420-432  ATV, links\n432.10  SSB, weak signal\n435-438  satellites\n440-445  repeaters\n  input +5 MHz above\n  (Auto offset sets it)\n446.00  national simplex\n441.00  DMR simplex",
	"1-7  462.5625-.7125\n  5 W, shared with FRS\n8-14  467.5625-.7125\n  0.5 W, narrow\n15-22  462.550-.725\n  50 W, repeater outputs\nRepeater input +5 MHz\nGMRS needs a licence\n(FCC, no test, 10 years)",
	"R  readability 1-5\n  1 unreadable, 5 perfect\nS  strength 1-9\n  S9 = -73 dBm (HF),\n  -93 dBm (VHF/UHF)\nT  tone 1-9 (CW)\n59  a perfect phone report\n599  a perfect CW report",
	"NOAA weather radio\n1  162.550   5  162.450\n2  162.400   6  162.500\n3  162.475   7  162.525\n4  162.425\nThe Weather app shows\nwhich one is strongest",
	"CTCSS often used here:\n100.0  103.5  110.9\n114.8  123.0  127.3\n131.8  136.5  141.3\n146.2  151.4  156.7\nTools > Tone scan finds\nthe one a station uses",
};
#define NREF ((int)(sizeof ref_title / sizeof ref_title[0]))
static int ref_page, ref_top;
static void ref_draw(void)
{
	app_title(ref_title[ref_page]);
	gfx_round(CARD_X, 50, CARD_W, 220, 14, C_CARD, C_BG);
	const char *s = ref_text[ref_page];
	int line = 0, y = 58;
	while (*s) {
		char l[40]; int n = 0;
		while (*s && *s != '\n' && n < 39) l[n++] = *s++;
		l[n] = 0; if (*s == '\n') s++;
		if (line++ < ref_top) continue;
		if (y > 250) break;
		char *gap = 0; for (int i = 1; l[i] && l[i + 1] && l[i + 2]; i++) if (l[i] == ' ' && l[i + 1] == ' ' && l[i + 2] == ' ') { gap = &l[i]; break; }		// two columns: the second one lined up at the middle
		if (gap && gap != l) { char *r = gap; while (*r == ' ') r++; *gap = 0; gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD); gfx_text(&f_small, 112, y, r, C_TEXT, C_CARD); }
		else gfx_text(&f_small, 14, y, l, C_TEXT, C_CARD);
		y += 20;
	}
	char t[80], *p = put_u(t, (uint32_t)ref_page + 1, 1, ' '); *p++ = '/'; p = put_u(p, NREF, 1, ' '); put_s(p, "   P1 P2: page   Up/Down");
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, t, C_DIM, C_BG);
}
static void ref_key(int k)
{
	if (k == K_P2 || k == K_P1) { ref_page = (ref_page + (k == K_P2 ? 1 : NREF - 1)) % NREF; ref_top = 0; }
	else if (k == K_DOWN) { int n = 1; for (const char *s = ref_text[ref_page]; *s; s++) n += *s == '\n'; if (ref_top + 10 < n) ref_top++; }
	else if (k == K_UP) { if (ref_top) ref_top--; }
	else return;
	ref_draw();
}
// ---- CB: the 40 US channels, receive only (the radio may not transmit there), AM like most CB traffic ----
static const uint16_t cb_khz[40] = { 26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055, 27065, 27075, 27085, 27105, 27115,
	27125, 27135, 27155, 27165, 27175, 27185, 27205, 27215, 27225, 27255, 27235, 27245, 27265, 27275, 27285, 27295, 27305,
	27315, 27325, 27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405 };	// (23 sits between 25 and 26)
// 1.1.3: Settings > CB channels: the same 40 in AM or FM, Poland's "zeros" (5 kHz lower), or the UK's 27/81 band in FM
static uint32_t cb_hz(int i)
{
	int r = settings[SET_CBREG].v;
	if (r == 4) return 27601250u + 10000u * (uint32_t)i;		// UK FM: 27.60125-27.99125 MHz
	return (uint32_t)cb_khz[i] * 1000u - (r == 2 || r == 3 ? 5000u : 0u);
}
static void cb_row(int i, char *a, char *b)
{
	char *p = put_s(a, "CH "); p = put_u(p, (uint32_t)i + 1, 1, ' ');
	if (settings[SET_CBREG].v != 4) { if (i == 8) put_s(p, "  emergency"); else if (i == 18) put_s(p, "  highway"); }
	uint32_t hz = cb_hz(i);
	p = put_u(b, hz / 1000000u, 1, ' '); *p++ = '.'; p = put_u(p, hz / 1000u % 1000u, 3, '0');
	if (hz % 1000u) put_u(p, hz % 1000u / 10u, 2, '0');
}
static int cb_i = 18;
static void cb_open(void) { list_set(40, cb_i, cb_row); }
static void cb_draw(void) { int r = settings[SET_CBREG].v; list_draw("CB radio", r == 1 || r == 3 || r == 4 ? "OK: listen (FM, receive only)" : "OK: listen (AM, receive only)"); }

// ---- Clone to radio: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable ----
static void clone_draw(void)
{
	app_title("Clone to radio");
	empty_card_at(52, IC_DUAL, C_TEAL, "Copy to another DM-32", "Settings and channels go over", "a radio-to-radio clone cable");
	gfx_text_c(&f_tiny, SAFE_W / 2, 220, "Other radio: WaveX " VERSION, C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 236, "turned on, Cable = PC link", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 252, "It keeps its own IDs, keys, PIN", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 276, "OK: send   Back: leave", C_DIM, C_BG);
}
static void clone_key(int k)
{
	if (k != K_OK) return;
	toast("Sending...");
	const char *why = port_clone();
	toast(why[0] ? why : "Copied, other radio restarts");
}

// ---- a line, pixel by pixel (the needle, the compass arrow) ----
static void line(int x0, int y0, int x1, int y1, int w, color_t c)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx - dy;
	for (;;) {
		gfx_fill(x0 - w / 2, y0 - w / 2, w, w, c);
		if (x0 == x1 && y0 == y1) break;
		int e2 = 2 * e;
		if (e2 > -dy) { e -= dy; x0 += sx; }
		if (e2 < dx) { e += dx; y0 += sy; }
	}
}
// ---- S-meter: an analog needle, S1 to S9+40, with a peak marker ----
#define SM_CX (SAFE_W / 2)
#define SM_CY 210
#define SM_R 92
static int sm_ang, sm_peak = -999, sm_ref = -999; static uint32_t sm_peak_ms;	// sm_ref: antenna check, antenna A's level
static int sm_angle(int dbm) { int a = (dbm + 141) * 1000 / 100; return a < 0 ? 0 : a > 1000 ? 1000 : a; }	// -141..-41 dBm over the arc (0-1000)
static void sm_xy(int a, int r, int *x, int *y) { double t = M_PI_D * (0.9 - 0.8 * a / 1000.0); *x = SM_CX + (int)(r * m_cos(t)); *y = SM_CY - (int)(r * m_sin(t)); }
static void smeter_scale(void)
{
	static const char *const lab[] = { "1", "3", "5", "7", "9", "+20", "+40" };
	static const int db[] = { -141, -129, -117, -105, -93, -73, -53 };
	gfx_round(CARD_X, 50, CARD_W, 196, 14, C_CARD, C_BG);
	for (int a = 0; a <= 1000; a += 10) { int x, y; sm_xy(a, SM_R, &x, &y); gfx_fill(x, y, 2, 2, a > 480 ? C_RED : C_DIM); }
	for (int i = 0; i < 7; i++) {
		int a = sm_angle(db[i]), x0, y0, x1, y1;
		sm_xy(a, SM_R, &x0, &y0); sm_xy(a, SM_R - 8, &x1, &y1); line(x0, y0, x1, y1, 2, i > 4 ? C_RED : C_TEXT);
		sm_xy(a, SM_R + 12, &x0, &y0); gfx_text_c(&f_tiny, x0, y0 - 7, lab[i], i > 4 ? C_RED : C_TEXT, C_CARD);
	}
	gfx_text_c(&f_tiny, SM_CX, 62, "S", C_DIM, C_CARD);
}
static void smeter_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) { app_title("S-meter"); smeter_scale(); sm_ang = -1; sm_peak = -999; gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: peak    #: antenna check", C_DIM, C_BG); }
	int a = sm_angle(d);
	if (d > sm_peak) { sm_peak = d; sm_peak_ms = 0; }
	if (a != sm_ang) {
		int x, y;
		int xs, ys;				// 1.5: the needle from outside the hub, so the hub isn't painted over and back (issue #74)
		if (sm_ang >= 0) { sm_xy(sm_ang, SM_R - 12, &x, &y); sm_xy(sm_ang, 9, &xs, &ys); line(xs, ys, x, y, 3, C_CARD); }
		for (int k = 0; k <= 1000; k += 10) { int x2, y2; sm_xy(k, SM_R, &x2, &y2); gfx_fill(x2, y2, 2, 2, k > 480 ? C_RED : C_DIM); }
		sm_xy(a, SM_R - 12, &x, &y); sm_xy(a, 9, &xs, &ys); line(xs, ys, x, y, 3, C_ORANGE);
		if (sm_ang < 0) gfx_round(SM_CX - 6, SM_CY - 6, 12, 12, 6, C_TEXT, C_CARD);
		sm_ang = a;
	}
	// 1.5: the figures each painted once (cleared first ten times a second: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); p = put_s(p, " dBm   peak ");
	p = put_s(p, sm_peak < 0 ? "-" : ""); put_u(p, (uint32_t)(sm_peak < 0 ? -sm_peak : sm_peak), 1, ' ');
	gfx_text_box(&f_small, CARD_X + 8, 222, CARD_W - 16, 20, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - (CARD_X + 8), 0, t, C_TEXT, C_CARD);
	t[0] = 0;
	if (sm_ref > -999) {			// antenna check: this antenna against antenna A (the same signal, swap antennas)
		int df = d - sm_ref;
		p = put_s(t, "vs antenna A: "); *p++ = df < 0 ? '-' : '+'; p = put_u(p, (uint32_t)(df < 0 ? -df : df), 1, ' '); put_s(p, " dB");
	}
	gfx_text_box(&f_small, 0, 252, SAFE_W, 20, (SAFE_W - gfx_text_w(&f_small, t)) / 2, 0, t, sm_ref > -999 && d - sm_ref >= 0 ? C_GREEN : C_ORANGE, C_BG);
}

static void nav_goto(int kind, const char *name, int32_t la, int32_t lo);	// (nav.inc)
// ---- Waypoints: three places saved from the GPS (saved.x[230..253]); how far and which way, and your course ----
#define NWP 3
static int wp_i;
static int32_t wp_get(int i, int lon) { const uint8_t *b = &saved.x[230 + 8 * i + (lon ? 4 : 0)]; return (int32_t)((uint32_t)b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24); }
static int wp_have(int i) { int32_t a = wp_get(i, 0); return a != 0 && a != -1 && a >= -9000000 && a <= 9000000; }
static void wp_set(int i, int32_t la, int32_t lo) { uint8_t *b = &saved.x[230 + 8 * i]; for (int k = 0; k < 4; k++) { b[k] = (uint8_t)(la >> (8 * k)); b[4 + k] = (uint8_t)(lo >> (8 * k)); } settings_dirty(); }
static int wp_bearing(int32_t la, int32_t lo)		// degrees from north, 0-359 (great circle, geo.h)
{
	return geo_bearing_e5(gps.lat_e5, gps.lon_e5, la, lo);
}
static const char *dir16(int b) { static const char *const n[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" }; return n[((b * 10 + 112) / 225) % 16]; }
static void nav_tri(int x0, int y0, int x1, int y1, int x2, int y2, color_t c);	// (nav.inc)
static void circle(int cx, int cy, int d, color_t c, color_t bg);	// (calls.inc)
static char *put_dist_m(char *p, uint32_t m)	// 1.5: metres (feet) when close, else as put_dist10
{
	int u = ui_units();
	if (u != 2 && m < 1000) { p = put_u(p, m, 1, ' '); return put_s(p, " m"); }
	if (u == 2 && m < 300) { p = put_u(p, m * 328 / 100, 1, ' '); return put_s(p, " ft"); }
	return put_dist10(p, (m + 50) / 100);
}
// 1.5 (GitHub #75: "only a point and a line"): an arrow with a head, the four points of the compass, the distance and
// the bearing in large, where you are, and when you are there; the rose is drawn again only when what it shows changes
static uint32_t wp_key = 0xFFFFFFFFu;
static uint8_t wp_there;
static void wp_arrow(int cx, int cy, int r, int b, int w, color_t c)
{
	double t2 = b * M_PI_D / 180, sn = m_sin(t2), cs = m_cos(t2);
	int xe = cx + (int)((r - 4) * sn), ye = cy - (int)((r - 4) * cs);		// the tip
	int xb = cx + (int)((r - 20) * sn), yb = cy - (int)((r - 20) * cs);		// the base of the head
	line(cx, cy, xb, yb, w, c);
	nav_tri(xe, ye, xb + (int)(9 * cs), yb + (int)(9 * sn), xb - (int)(9 * cs), yb - (int)(9 * sn), c);
}
static void waypt_draw(int full)
{
	char t[80], *p;
	const int cx = SAFE_W / 2, cy = 162, r = 50;
	int have = wp_have(wp_i), fix = gps.fix;
	int32_t la = have ? wp_get(wp_i, 0) : 0, lo = have ? wp_get(wp_i, 1) : 0;
	uint32_t m = have && fix ? geo_metres_e5(gps.lat_e5, gps.lon_e5, la, lo) : 0;
	int there = have && fix && m < 30, b = have && fix && !there ? wp_bearing(la, lo) : -1;
	int course = fix && gps.speed_kmh10 >= 30 ? (gps.course10 + 5) / 10 % 360 : -1;	// moving: your course as a thin line
	uint32_t key = (uint32_t)wp_i | (uint32_t)have << 2 | (uint32_t)fix << 3 | (uint32_t)there << 4 | (uint32_t)(b + 1) << 5 | (uint32_t)(course + 1) << 14;
	if (full) {
		app_title("Waypoints");
		gfx_round(CARD_X, 50, CARD_W, 212, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "1-3: pick   OK: save here   *: delete", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "#: GO TO, with turn and time left", C_DIM, C_BG);
		wp_key = 0xFFFFFFFFu;
	}
	if ((key & 7u) != (wp_key & 7u)) {			// the three, as pills, and the point's own position
		for (int i = 0; i < NWP; i++) {
			color_t c = i == wp_i ? C_BLUE : wp_have(i) ? C_GROUP : C_SEP;
			gfx_round(18 + i * 64, 58, 56, 26, 13, c, C_CARD);
			char n[9] = "Point "; n[6] = (char)('1' + i); n[7] = 0;
			gfx_text_c(&f_tiny, 46 + i * 64, 63, n, i == wp_i ? C_WHITE : C_TEXT, c);
		}
		if (have) { p = put_coord(t, la, 0); p = put_s(p, "  "); put_coord(p, lo, 1); } else put_s(t, "Empty: OK saves where you are");
		gfx_text_box(&f_tiny, CARD_X + 4, 88, CARD_W - 8, 14, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 1, t, C_DIM, C_CARD);
	}
	if (key != wp_key) {					// the rose: north up, the arrow points at the waypoint
		circle(cx, cy, 2 * r + 8, C_CARD, C_CARD);
		for (int a = 0; a < 360; a += 6) { double t2 = a * M_PI_D / 180; gfx_fill(cx + (int)(r * m_sin(t2)), cy - (int)(r * m_cos(t2)), 2, 2, a % 90 ? C_SEP : C_DIM); }
		gfx_text_c(&f_tiny, cx, cy - r + 5, "N", C_RED, C_CARD);
		gfx_text_c(&f_tiny, cx, cy + r - 16, "S", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx + r - 9, cy - 6, "E", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, cx - r + 9, cy - 6, "W", C_DIM, C_CARD);
		if (course >= 0) { double t2 = course * M_PI_D / 180; line(cx, cy, cx + (int)((r - 10) * m_sin(t2)), cy - (int)((r - 10) * m_cos(t2)), 1, C_DIM); }
		if (!fix) gfx_text_c(&f_small, cx, cy - 10, "Needs a GPS fix", C_DIM, C_CARD);
		else if (!have) gfx_text_c(&f_small, cx, cy - 10, "Empty", C_DIM, C_CARD);
		else if (there) { circle(cx, cy, 34, C_GREEN, C_CARD); gfx_text_c(&f_small, cx, cy - 9, "OK", ink_on(C_GREEN), C_GREEN); }
		else { wp_arrow(cx, cy, r, b, 4, C_GREEN); circle(cx, cy, 10, C_TEXT, C_CARD); }
		wp_key = key;
	}
	// the figures, in panels (no flicker when they change)
	if (!fix || !have) put_s(t, fix ? "OK saves where you are" : "Waiting for the GPS");
	else { p = put_dist_m(t, m); if (b >= 0) { p = put_s(p, "   "); p = put_u(p, (uint32_t)b, 1, ' '); p = put_s(p, " deg "); put_s(p, dir16(b)); } }
	gfx_text_box(fix && have ? &f_med : &f_small, CARD_X + 4, 216, CARD_W - 8, 24, (CARD_W - 8 - gfx_text_w(fix && have ? &f_med : &f_small, t)) / 2, fix && have ? 0 : 4, t, fix && have ? C_TEXT : C_DIM, C_CARD);
	color_t c2 = C_DIM;
	if (there) { put_s(t, ui_units() == 2 ? "You are there (within 100 ft)" : "You are there (within 30 m)"); c2 = C_GREEN; }
	else if (fix) { p = put_s(t, "You "); p = put_coord(p, gps.lat_e5, 0); p = put_s(p, " "); put_coord(p, gps.lon_e5, 1); }
	else put_s(t, "Outside, with a view of the sky");
	gfx_text_box(&f_tiny, CARD_X + 4, 242, CARD_W - 8, 16, (CARD_W - 8 - gfx_text_w(&f_tiny, t)) / 2, 2, t, c2, C_CARD);
	if (there && !wp_there) toast("You have arrived");
	wp_there = (uint8_t)(have && fix && m < 60 ? (there || wp_there) : 0);	// (again only after 60 m away)
}
static void waypt_key(int k)
{
	if (k >= K_1 && k <= K_3) wp_i = k - K_1;
	else if (k == K_P1 || k == K_P2 || k == K_UP || k == K_DOWN) wp_i = (wp_i + (k == K_P2 || k == K_DOWN ? 1 : NWP - 1)) % NWP;
	else if (k == K_OK) { if (!gps.fix) { toast("No GPS fix yet"); return; } wp_set(wp_i, gps.lat_e5, gps.lon_e5); toast("Saved here"); }
	else if (k == K_STAR) { wp_set(wp_i, 0, 0); toast("Deleted"); }
	else if (k == K_HASH) { if (!wp_have(wp_i)) { toast("Empty: OK saves here"); return; } char n[8] = "Point "; n[6] = (char)('1' + wp_i); n[7] = 0; nav_goto(2, n, wp_get(wp_i, 0), wp_get(wp_i, 1)); return; }
	else return;
	waypt_draw(0);
}

// ---- DTMF dialer: type a sequence, # sends it on the air (FM), 100 ms a digit ----
static char df_txt[24]; static int df_n;
static void dtmf_draw(int full)
{
	if (full) { app_title("DTMF dialer"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9 * #: digits   P1 P2: A B", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: send on air   Back: delete", C_DIM, C_BG); }
	gfx_round(CARD_X, 60, CARD_W, 70, 14, C_CARD, C_BG);
	if (df_n) text_fit(&f_big, 14, 82, df_txt, C_TEXT, C_CARD, SAFE_W - 10);
	else gfx_text_c(&f_med, SAFE_W / 2, 84, "Type digits", C_SEP, C_CARD);
	gfx_round(CARD_X, 140, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 150, "Repeater control, autopatch,", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 166, "EchoLink and AllStar nodes", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 194, "While talking on FM, the", C_DIM, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 210, "keypad sends DTMF too", C_DIM, C_CARD);
}
static int dtmf_back(void) { if (!df_n) return 0; df_txt[--df_n] = 0; dtmf_draw(0); return 1; }
static void dtmf_key(int k)
{
	char c = 0;
	if (k >= K_0 && k <= K_9) c = (char)('0' + k - K_0);
	else if (k == K_STAR) c = '*'; else if (k == K_HASH) c = '#'; else if (k == K_P1) c = 'A'; else if (k == K_P2) c = 'B';
	if (c) { if (df_n < 22) { df_txt[df_n++] = c; df_txt[df_n] = 0; } dtmf_draw(0); return; }
	if (k != K_OK || !df_n) return;
	if (rv.mode) { toast("DTMF needs an FM channel"); return; }
	if (!radio_ptt(1)) { toast(radio_tx_why()); return; }
	delay_ms(dtmflead_ms[settings[SET_DTMFLEAD].v % 6]);	// EA7JRS (#66): Settings > FM > DTMF lead-in, for repeaters and EchoLink
	for (int i = 0; i < df_n; i++) { radio_dtmf(df_txt[i]); delay_ms(100); radio_tick_dtmf_off(); delay_ms(60); }
	delay_ms(150); radio_ptt(0);
	toast("Sent");
	dtmf_draw(1);
}

// ---- WIRES-X: poll a node (DX/Status, the DX key on a Yaesu radio), browse its room list, connect either to a room
// picked from the list (its exact ID is echoed back, so a node code like an openSPOT profile works, not just a number)
// or to a 5-digit ID typed in, and disconnect (YSF channel; the node answers over the air). Two views: node and list. ----
static void multitap(char *s, int max, int k);		// shared multi-tap letter entry (defined later in wx11.inc)
static void multitap_reset(void);			// clear multi-tap state so the next key starts a fresh character
static uint32_t wx_room_in; static int wx_n; static uint32_t wx_seen, wx_list_seen;
static int wx_view;			// 0 = node (status + manual connect), 1 = the room list, 2 = search-text entry
static uint32_t wx_load_ms;		// time spent waiting for a list reply; past the timeout we say the node didn't answer
static int wx_timedout;			// 1 once we have given up waiting (some nodes, e.g. an openSPOT, never answer ALL)
static int wx_fetching;			// 1 while a P2 "more" page is on its way (cleared when it lands or times out)
static uint32_t wx_fetch_ms;		// how long that page has been awaited
static uint16_t wx_fetch_base;		// ysf.wx_nrooms when a "more" page went out; if the list doesn't grow past it, the node is repeating itself
static int wx_list_full;		// 1 once a "more" page brought nothing new: we hold all the node will give, so stop offering "more"
static char wx_search[17];		// the room-name search string being typed / last searched
static int wx_list_search;		// 1 if the current list is search results (so "more" pages the search, not the full list)
static uint32_t wx_req_seq;		// ysf.wx_list_seq captured when a request went out; a reply advancing it means the node answered
static int wx_connecting;		// 1 after a connect request: show "Connecting..." until the node reports Linked, we re-poll, or it times out
static uint32_t wx_conn_ms, wx_conn_seq;	// how long that connect has been in flight, and ysf.wx_stat_seq when it went out (a reply advancing it is a NEW status; wx_stat_seq, not wx_seq, because the connect TX retunes and resets wx_seq)
static int wx_conn_polled;		// 1 once we have re-polled the node's status during a pending connect (one extra DX, to learn the outcome)
static int wx_more(void) { return !wx_list_full && ysf.wx_nrooms < ysf.wx_total && ysf.wx_nrooms < WX_MAXROOMS; }	// another page to fetch (unless a page already proved the node is just repeating its list)
static int wx_request_list(void)	// ask the node for the room list from the top (a fresh browse, or a retry if a reply was lost)
{
	ysf_wx_list_reset();
	if (!radio_ysf_wx(4, 1)) { toast(radio_tx_why()); return 0; }
	lst_i = lst_top = 0; wx_load_ms = 0; wx_timedout = 0; wx_list_search = 0; wx_list_full = 0; wx_req_seq = ysf.wx_list_seq; toast("Loading rooms...");
	return 1;
}
static int wx_run_search(uint32_t start)	// search by name; start 1 is a fresh search (clears the list), higher pages it
{
	if (start <= 1) { ysf_wx_list_reset(); lst_i = lst_top = 0; wx_list_full = 0; }
	if (!radio_ysf_wx_search(wx_search, start)) { toast(radio_tx_why()); return 0; }
	wx_load_ms = 0; wx_timedout = 0; wx_list_search = 1; wx_req_seq = ysf.wx_list_seq;
	return 1;
}
static void wx_room_row(int i, char *a, char *b)	// a room: its name (or ID) on the left, the ID (with a node count if any) right
{
	wx_room_t *r = &ysf.wx_rooms[i];
	put_s(a, r->name[0] ? r->name : r->id);
	char *p = b;
	if (r->count) { p = put_u(p, r->count, 1, ' '); p = put_s(p, "  "); }	// connected-node count; a node that doesn't report it (openSPOT) sends 0
	put_s(p, r->id);
}
static void wx_list_draw(int full)
{
	if (!ysf.wx_nrooms) {		// waiting for the node's reply (a taller list card paints over this one once it lands)
		if (full) app_title("WIRES-X rooms");
		gfx_round(6, LIST_Y, 208, LROW_H, 14, C_CARD, C_BG);
		// A reply that advanced wx_list_seq but brought no rooms is a genuine empty result, not a lost reply: say so plainly
		// and don't let the timeout repaint it as "no reply". The orange timeout is reserved for a node that never answered.
		const char *msg; uint16_t col = C_DIM;
		if (ysf.wx_list_seq != wx_req_seq) msg = wx_list_search ? "No rooms match" : "No rooms listed";
		else if (wx_timedout) { msg = "No reply from node"; col = C_ORANGE; }
		else msg = "Loading rooms...";
		gfx_text_c(&f_small, SAFE_W / 2, LIST_Y + 14, msg, col, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, LIST_Y + LROWS * LROW_H + 8, "OK: retry   Back: node", C_DIM, C_BG);
	} else {
		char hint[48];
		if (wx_fetching) put_s(hint, "Loading more rooms...");	// a P2 page is still on its way
		else { char *p = put_s(hint, "OK: connect   "); put_s(p, wx_more() ? "P2: more   Back: node" : "Back: node"); }
		// Show the count we actually hold, never the node's claimed grand total: that total is unreliable (openSPOT clamps it to
		// 999 and can overcount), so "Rooms 7" is honest where "7 of 8" only confused. wx_total still gates "more" (see wx_more).
		char title[32]; char *q = put_s(title, "Rooms  "); put_u(q, ysf.wx_nrooms, 1, ' ');
		list_set(ysf.wx_nrooms, lst_i < ysf.wx_nrooms ? lst_i : 0, wx_room_row);
		list_draw(title, hint);
	}
	wx_seen = ysf.wx_seq; wx_list_seen = ysf.wx_list_seq;
}
static void wiresx_draw(int full)
{
	char t[80], *p;
	if (wx_view == 1) { wx_list_draw(full); return; }
	if (wx_view == 2) {		// typing a room-name search
		if (full) { app_title("Search rooms"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9: letters   #: delete", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: search   Back: cancel", C_DIM, C_BG); }
		gfx_round(CARD_X, 90, CARD_W, 74, 14, C_CARD, C_BG);
		gfx_text(&f_tiny, 14, 96, "NAME CONTAINS", C_DIM, C_CARD);
		p = put_s(t, wx_search); put_s(p, "_");
		gfx_text_c(gfx_text_w(&f_med, t) <= CARD_W - 16 ? &f_med : &f_small, SAFE_W / 2, 128, t, C_TEXT, C_CARD);
		return;
	}
	if (full) { app_title("WIRES-X"); gfx_text_c(&f_tiny, SAFE_W / 2, 262, "OK: DX/Status   P1: rooms   P2: search", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 278, "0-9 + #: connect   *: disconnect", C_DIM, C_BG); }
	gfx_round(CARD_X, 52, CARD_W, 110, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "NODE", C_DIM, C_CARD);
	if (ysf.wx_seq) {		// we have heard the node at least once: show its id and name
		if (ysf.wx_node_id) { p = put_u(t, ysf.wx_node_id, 5, '0'); p = put_s(p, "  "); put_s(p, ysf.wx_node); }	// numeric node id + name
		else put_s(t, ysf.wx_node);		// a node with a non-numeric id (openSPOT): just its name, not "00000"
		text_fit(&f_med, 14, 74, t, C_TEXT, C_CARD, SAFE_W - 10);
	}
	if (wx_connecting) gfx_text(&f_small, 14, 102, "Connecting...", C_CYAN, C_CARD);	// a connect is in flight; the node's first ack is not yet the link result
	else if (!ysf.wx_seq) {
		if (rv.mode == 6) { gfx_text(&f_small, 14, 76, "No status yet.", C_DIM, C_CARD); gfx_text(&f_small, 14, 96, "Press OK to ask the node.", C_DIM, C_CARD); }
		else gfx_text(&f_small, 14, 76, "Switch to YSF first", C_DIM, C_CARD);
	}
	else {
		static const char *const st[4] = { "Offline", "Busy", "Not linked", "Linked" };
		gfx_text(&f_small, 14, 102, st[ysf.wx_status & 3], ysf.wx_status == 3 ? C_GREEN : ysf.wx_status == 2 ? C_DIM : C_ORANGE, C_CARD);
		if (ysf.wx_status == 3) {
			p = put_s(t, "Room ");
			if (ysf.wx_room) { p = put_u(p, ysf.wx_room, 5, '0'); p = put_s(p, "  "); }	// numeric room number, if any
			put_s(p, ysf.wx_name);
			text_fit(&f_small, 14, 126, t, C_CYAN, C_CARD, SAFE_W - 10);
		}
	}
	gfx_round(CARD_X, 172, CARD_W, 74, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 178, "CONNECT TO ROOM", C_DIM, C_CARD);
	if (wx_n) { p = put_u(t, wx_room_in, (int)wx_n, '0'); for (int i = wx_n; i < 5; i++) *p++ = '-'; *p = 0; }
	else put_s(t, "-----");
	gfx_text_c(&f_big, SAFE_W / 2, 200, t, wx_n ? C_TEXT : C_SEP, C_CARD);
	wx_seen = ysf.wx_seq; wx_list_seen = ysf.wx_list_seq;
}
static void wiresx_key(int k)
{
	if (wx_view == 2) {			// typing a room-name search
		if (k >= K_0 && k <= K_9) { multitap(wx_search, 16, k); wiresx_draw(0); return; }
		if (k == K_HASH) { int n = (int)strlen(wx_search); if (n) wx_search[n - 1] = 0; multitap_reset(); wiresx_draw(0); return; }	// delete; forget the last tap so re-pressing the same key appends
		if (k == K_OK) {
			if (!wx_search[0]) { toast("Type a few letters"); return; }
			if (wx_run_search(1)) { wx_view = 1; toast("Searching..."); wiresx_draw(1); }
			return;
		}
		return;
	}
	if (wx_view == 1) {			// the room list
		if (k == K_OK) {
			if (!ysf.wx_nrooms) { if (wx_list_search) { wx_run_search(1); } else wx_request_list(); wiresx_draw(1); return; }	// still loading / lost: try again
			if (lst_i >= ysf.wx_nrooms) return;
			if (!radio_ysf_wx_sel(ysf.wx_rooms[lst_i].id)) { toast(radio_tx_why()); return; }	// echo the node's own ID back
			wx_connecting = 1; wx_conn_ms = 0; wx_conn_polled = 0; wx_conn_seq = ysf.wx_stat_seq;
			toast("Connecting..."); wx_view = 0; wx_n = 0; wx_room_in = 0; wiresx_draw(1); return;
		}
		if (k == K_P2) {		// fetch the next page, of either the full list or the current search
			if (!wx_more()) toast("That's all of them");
			else if (wx_list_search ? radio_ysf_wx_search(wx_search, ysf.wx_nrooms + 1u) : radio_ysf_wx(4, ysf.wx_nrooms + 1u)) { wx_fetching = 1; wx_fetch_ms = 0; wx_fetch_base = ysf.wx_nrooms; wiresx_draw(0); }
			else toast(radio_tx_why());
			return;
		}
		if (list_key(k)) wx_list_draw(0);
		return;
	}
	if (k >= K_0 && k <= K_9) { if (wx_n < 5) { wx_room_in = wx_room_in * 10 + (uint32_t)(k - K_0); wx_n++; } wiresx_draw(0); return; }
	if (k == K_P1) { if (wx_request_list()) { wx_view = 1; wiresx_draw(1); } return; }	// browse the node's room list
	if (k == K_P2) { wx_search[0] = 0; multitap_reset(); wx_view = 2; wiresx_draw(1); return; }	// search rooms by name (fresh multi-tap state)
	int cmd = k == K_OK ? 1 : k == K_HASH ? 2 : k == K_STAR ? 3 : 0;
	if (!cmd) return;
	if (cmd == 2 && wx_n != 5) { toast("Type the 5-digit room ID"); return; }
	if (!radio_ysf_wx(cmd, wx_room_in)) { toast(radio_tx_why()); return; }
	toast(cmd == 1 ? "Checking the node..." : cmd == 2 ? "Connecting..." : "Disconnecting...");
	if (cmd == 2) { wx_connecting = 1; wx_conn_ms = 0; wx_conn_polled = 0; wx_conn_seq = ysf.wx_stat_seq; wx_n = 0; wx_room_in = 0; }
	else wx_connecting = 0;		// a manual DX poll or a disconnect ends any pending "Connecting..." state
	wiresx_draw(0);
}
static int wiresx_back(void)
{
	if (wx_view) { wx_view = 0; wiresx_draw(1); return 1; }		// list or search -> back to the node view
	if (!wx_n) return 0;
	wx_n--; wx_room_in /= 10; wiresx_draw(0); return 1;
}

// ---- Network: the radio as a tiny IP host on the cable (net.h) ----
static uint32_t net_seen = 0xFFFFFFFF; static int net_was = -1;
static void net_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Network");
		gfx_round(CARD_X, 160, CARD_W, 98, 14, C_CARD, C_BG);
		gfx_text(&f_tiny, 14, 166, "ON THE COMPUTER", C_DIM, C_CARD);
		gfx_text(&f_tiny, 14, 184, "pppd <port> 115200 noauth local", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 200, "Browser: http://10.73.0.1", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 216, "Hamlib: NET rigctl 10.73.0.1:4532", C_TEXT, C_CARD);
		gfx_text(&f_tiny, 14, 232, "Full guide: the WaveX install page", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 268, "OK: Cable port to Network", C_DIM, C_BG);
	}
	int on = port_mode() == PORT_NET, up = on && net_up();
	gfx_round(CARD_X, 52, CARD_W, 98, 14, C_CARD, C_BG);
	gfx_text(&f_tiny, 14, 58, "LINK", C_DIM, C_CARD);
	gfx_text(&f_med, 14, 74, !on ? "Cable: not Network" : up ? "Connected" : "Waiting for PC", !on ? C_DIM : up ? C_GREEN : C_ORANGE, C_CARD);
	p = put_s(t, "Radio 10.73.0.1   "); put_s(p, up ? "PC .2" : "");
	gfx_text(&f_small, 14, 102, t, C_TEXT, C_CARD);
	p = put_s(t, "Requests "); put_u(p, net_hits(), 1, ' ');
	gfx_text(&f_small, 14, 124, t, C_DIM, C_CARD);
	net_seen = net_hits(); net_was = up;
}
static void net_key(int k)
{
	if (k == K_OK && port_mode() != PORT_NET) { port_set_mode(PORT_NET); toast("Cable port: Network"); net_draw(0); }
}

// ---- Flashlight: the screen all white at full light; any key ends it ----
static void light_draw(void) { gfx_clear(RGB(255, 255, 255)); backlight_full(); }

// ---- Signal graph: dBm on this frequency over the last 20 s, even with the squelch shut (antenna pointing) ----
#define GR_X 6
#define GR_Y 96
#define GR_W 208
#define GR_H 150
static int gr_x, gr_scale_auto, gr_lo = -130, gr_hi = -40, gr_win = 3;	// window: 2, 5, 10, 20, 30 s
static const uint8_t gr_secs[5] = { 2, 5, 10, 20, 30 };
static int16_t gr_v[GR_W];
static int gr_y(int dbm) { int y = GR_Y + GR_H - 1 - (dbm - gr_lo) * (GR_H - 1) / (gr_hi - gr_lo); return y < GR_Y ? GR_Y : y > GR_Y + GR_H - 1 ? GR_Y + GR_H - 1 : y; }
static void graph_labels(void)
{
	char t[80];
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		t[0] = '-'; put_u(t + 1, (uint32_t)-d, 1, ' '); gfx_text(&f_tiny, GR_X + 2, y - 14, t, C_DIM, C_CARD);
	}
}
static void graph_grid_col(int x)		// one column of the card with its grid lines (the sweep clears as it goes)
{
	int y0 = GR_Y;				// 1.5: the card between the grid dots, each pixel once (issue #74)
	for (int d = -40; d >= -120; d -= 20) if (d > gr_lo && d < gr_hi) {
		int y = gr_y(d);
		if (y > y0) gfx_fill(GR_X + x, y0, 1, y - y0, C_CARD);
		if (y >= y0) { gfx_fill(GR_X + x, y, 1, 1, C_GROUP); y0 = y + 1; }
	}
	if (y0 < GR_Y + GR_H) gfx_fill(GR_X + x, y0, 1, GR_Y + GR_H - y0, C_CARD);
}
static void graph_frame(void)
{
	gfx_round(GR_X - 2, GR_Y - 2, GR_W + 4, GR_H + 4, 6, C_CARD, C_BG);
	for (int d = -120; d <= -40; d += 20) if (d > gr_lo && d < gr_hi) gfx_fill(GR_X, gr_y(d), GR_W, 1, C_GROUP);
	graph_labels();
}
static void graph_draw(int full)
{
	char t[80], *p;
	int d = rf.dbm;
	if (full) {
		app_title("Signal graph");
		p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
		gfx_text_c(&f_small, SAFE_W / 2, 52, t, C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, gr_scale_auto ? "OK: fixed scale   (auto now)" : "OK: auto scale   (fixed now)", C_DIM, C_BG);
		{ char w[80], *q = put_s(w, "Up/Down: "); q = put_u(q, gr_secs[gr_win], 1, ' '); put_s(q, " s across"); gfx_text_c(&f_tiny, SAFE_W / 2, 286, w, C_DIM, C_BG); }
		graph_frame();
		for (int i = 0; i < GR_W; i++) gr_v[i] = -200;
		gr_x = 0;
	}
	// the value now, big, on the right of the frequency line (1.5: painted once, not cleared first: issue #74)
	p = put_s(t, d < 0 ? "-" : ""); p = put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' '); put_s(p, " dBm");
	gfx_text_box(&f_med, 0, 70, SAFE_W, 24, (SAFE_W - gfx_text_w(&f_med, t)) / 2, 0, t, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, C_BG);
	if (full) return;
	// a sweep: this column drawn, the next few cleared (no full redraw, no flicker)
	gr_v[gr_x] = (int16_t)d;
	graph_grid_col((gr_x + 3) % GR_W);	// (1.5: the two before it were cleared already, the last times)
	int prev = gr_v[(gr_x + GR_W - 1) % GR_W], y = gr_y(d), y0 = prev > -200 ? gr_y(prev) : y;
	int top = y < y0 ? y : y0, h = (y < y0 ? y0 - y : y - y0) + 2;
	{	// 1.5: this column in one pass, the card and its grid dots round the trace (issue #74)
		color_t bar = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_CYAN, run = 0; int rs = GR_Y, gy[5], ng = 0;
		for (int g = -120; g <= -40; g += 20) if (g > gr_lo && g < gr_hi) gy[ng++] = gr_y(g);
		for (int yy = GR_Y; yy <= GR_Y + GR_H; yy++) {
			color_t c = 0;
			if (yy < GR_Y + GR_H) { c = yy >= top && yy < top + h ? bar : C_CARD; if (c == C_CARD) for (int k = 0; k < ng; k++) if (gy[k] == yy) c = C_GROUP; }
			if (yy == GR_Y) run = c;
			else if (yy == GR_Y + GR_H || c != run) { gfx_fill(GR_X + gr_x, rs, 1, yy - rs, run); rs = yy; run = c; }
		}
		if (top + h > GR_Y + GR_H) gfx_fill(GR_X + gr_x, GR_Y + GR_H, 1, top + h - (GR_Y + GR_H), bar);	// (as before: the trace's last 2 rows)
	}
	gr_x = (gr_x + 1) % GR_W;
	if (gr_x == 36 || gr_x == 0) graph_labels();	// the sweep has passed the scale: put it back on top
	if (gr_scale_auto && gr_x == 0) {	// auto: the next sweep fitted to what this one saw
		int lo = 0, hi = -200;
		for (int i = 0; i < GR_W; i++) if (gr_v[i] > -200) { if (gr_v[i] < lo) lo = gr_v[i]; if (gr_v[i] > hi) hi = gr_v[i]; }
		if (hi > lo) { gr_lo = lo - 5; gr_hi = hi + 5 > gr_lo + 20 ? hi + 5 : gr_lo + 20; graph_frame(); }
	}
}

// ---- Tone: which CTCSS tone or DCS code the other station sends; OK keeps it ----
// (Copyright (C) 2026 Manuel - EA7JRS.) It tried the 50 tones one after another with the chip's tone squelch, which
// seldom got there in a short transmission, and knew no DCS. Now the flat discriminator audio goes to tonefind.c (the
// detector of the APRS LoRa+ app), which names the tone or the code in a second or two. Nothing is heard meanwhile.
// OK keeps what was found as the receive and the transmit tone or code (Settings > FM > CTCSS / DCS for one way only).
// saved.x[45] bit 0: DCS audio upside down (1.5: x[9] is a P25 scan system).
static uint32_t ts_ms;
static int ts_dbm = -160;
static void tone_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Tone");
		gfx_round(CARD_X, 52, CARD_W, 150, 14, C_CARD, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 222, "OK: keep (receive and transmit)", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 238, "Back: leave it   *: again", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "#: DCS the other way up", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Nothing is heard while it listens", C_DIM, C_BG);
	}
	gfx_fill(12, 56, 198, 142, C_CARD);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz");
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	if (tonefind.kind == 1) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "CTCSS found", C_GREEN, C_CARD);
		p = put_s(t, v_ctcss[tonefind.index]); put_s(p, " Hz");
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (tonefind.kind == 2) {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "DCS found", C_GREEN, C_CARD);
		p = put_s(t, "D"); *p++ = (char)('0' + (tonefind.value >> 6)); *p++ = (char)('0' + ((tonefind.value >> 3) & 7)); *p++ = (char)('0' + (tonefind.value & 7)); *p++ = tonefind.inverted ? 'I' : 'N'; *p = 0;
		gfx_text_c(&f_big, SAFE_W / 2, 116, t, C_TEXT, C_CARD);
	} else if (ts_dbm < -112) {
		gfx_text_c(&f_small, SAFE_W / 2, 110, "Waiting for a signal", C_DIM, C_CARD);
	} else {
		gfx_text_c(&f_small, SAFE_W / 2, 92, "Listening", C_ORANGE, C_CARD);
		gfx_text_c(&f_small, SAFE_W / 2, 120, tonefind.windows >= 3 ? "No tone or code so far" : "Have them talk", C_DIM, C_CARD);
	}
	{	// the signal, as a bar from -125 to -65 dBm
		int w = (ts_dbm + 125) * 3; if (w < 0) w = 0; if (w > 180) w = 180;
		gfx_fill(20, 168, 180, 5, C_GROUP); gfx_fill(20, 168, w, 5, tonefind.kind ? C_GREEN : C_CYAN);
		p = put_fix(t, ts_dbm, 0); put_s(p, " dBm");
		gfx_text_c(&f_tiny, SAFE_W / 2, 178, t, C_DIM, C_CARD);
	}
}
static void tone_open(void)
{
	if (!radio_is_vfo()) radio_vfo(rv.hz);	// the VFO on this frequency: its tone is ours to change
	ts_ms = 0; ts_dbm = -160;
	tonefind_dcs_swap = saved.x[45] & 1;
	radio_tone_find(1);
}
static void tone_tick(uint32_t ms)
{
	static uint8_t shown; static uint16_t shown_w;
	if ((ts_ms += ms) < 250) return;
	ts_ms = 0;
	int d = rf_level();
	if (d != ts_dbm || tonefind.kind != shown || tonefind.windows != shown_w) { ts_dbm = d; shown = tonefind.kind; shown_w = tonefind.windows; tone_draw(0); }
}
static void tone_set(int tx, int rx, uint8_t v) { settings[tx].v = settings[rx].v = v; *slot(tx) = *slot(rx) = v; }
static void tone_leave(int keep)
{
	int kind = tonefind.kind, index = tonefind.index, inv = tonefind.inverted;
	radio_tone_find(0);
	if (!keep || !kind) return;		// (the finder never touched the VFO's own tones)
	if (kind == 1) { tone_set(SET_DCS, SET_RDCS, 0); tone_set(SET_TONE, SET_RTONE, (uint8_t)index); radio_set_tone(ctcss[index]); radio_set_rtone(ctcss[index]); }
	else { tone_set(SET_TONE, SET_RTONE, 0); tone_set(SET_DCS, SET_RDCS, (uint8_t)(index + 1 + (inv ? 104 : 0))); settings_apply(SET_DCS); settings_apply(SET_RDCS); }
	settings_dirty();
}
static void tone_key(int k)
{
	if (k == K_STAR) tonefind_reset();
	else if (k == K_HASH) { saved.x[45] ^= 1; tonefind_dcs_swap = saved.x[45] & 1; settings_dirty(); tonefind_reset(); toast(saved.x[45] & 1 ? "DCS read upside down" : "DCS read as it comes"); }
	else return;
	tone_draw(0);
}

static void cwb_draw(int full); static void cwb_key_in(int k); static uint8_t mo_page;	// (cwb.inc: the CW beacon, the app's second page)
// ---- Morse: type a message; OK plays it here (practice), # sends it on the air (FM, a 700 Hz tone);
// * a practice group: five random letters played, shown after ----
static char mo_txt[33]; static int mo_n, mo_tap = -1, mo_tapi, mo_wpm = 15; static uint32_t mo_tap_ms;
static char mo_quiz[8]; static int mo_show;
static const char *const mo_code[36] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
	".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
	"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
static void morse_draw(int full)
{
	char t[80], *p;
	if (mo_page) { cwb_draw(full); return; }
	if (full) {
		app_title("Morse");
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Down: CW beacon and fox", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 254, "OK: play here   #: send on air", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "*: practice   P1 P2: speed   Back: del", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 52, CARD_W, 190, 14, C_CARD, C_BG);
	p = put_u(t, (uint32_t)mo_wpm, 1, ' '); put_s(p, " words a minute");
	gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
	text_fit(&f_med, 16, 92, mo_n ? mo_txt : "Type a message", mo_n ? C_TEXT : C_DIM, C_CARD, 206);
	if (mo_n) {				// the code of the last letter, as dots and dashes
		char c = mo_txt[mo_n - 1]; int k = c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + c - '0' : -1;
		if (k >= 0) gfx_text_c(&f_big, SAFE_W / 2, 130, mo_code[k], C_YELLOW, C_CARD);
	}
	if (mo_quiz[0]) gfx_text_c(&f_med, SAFE_W / 2, 196, mo_show ? mo_quiz : "? ? ? ? ?", mo_show ? C_GREEN : C_DIM, C_CARD);
}
static int morse_send(const char *s, int air)	// plays (air: keys the radio, a tone instead of the mic); 0 refused
{
	uint32_t dot = 1200 / (uint32_t)mo_wpm;
	if (air) { if (!radio_ptt(1)) { toast(radio_tx_why()); return 0; } delay_ms(300); }
	for (; *s; s++) {
		wd_feed();		// 1.5: a long text at 5 wpm takes longer than the watchdog's 4 s (Settings > Watchdog)
		if (*s == ' ') { delay_ms(dot * 7); continue; }
		int k = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= '0' && *s <= '9' ? 26 + *s - '0' : -1;
		if (k < 0) continue;
		for (const char *c = mo_code[k]; *c; c++) {
			wd_feed();
			uint32_t len = *c == '-' ? dot * 3 : dot;
			if (air) { c7_tone(700); delay_ms(len); c7_tone(0); delay_ms(dot); }
			else { beep_tone(700, len); beep_tone(0, dot); }
		}
		if (air) delay_ms(dot * 2); else beep_tone(0, dot * 2);
	}
	if (air) { delay_ms(200); radio_ptt(0); } else beep_done();
	return 1;
}
static void morse_key(int k)
{
	if (mo_page) { cwb_key_in(k); return; }
	if (k == K_DOWN || k == K_UP) { mo_tap = -1; mo_page = 1; cwb_draw(1); return; }
	if (k >= K_0 && k <= K_9) {
		static const char *const mt[10] = { " 0", "1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
		int d = k - K_0, n = (int)strlen(mt[d]);
		if (d == mo_tap && mo_tap_ms < 1000 && mo_n) { mo_tapi = (mo_tapi + 1) % n; mo_txt[mo_n - 1] = mt[d][mo_tapi]; }
		else if (mo_n < 32) { mo_tapi = 0; mo_txt[mo_n++] = mt[d][0]; mo_txt[mo_n] = 0; }
		mo_tap = d; mo_tap_ms = 0; morse_draw(0); return;
	}
	mo_tap = -1;
	if (k == K_P1 || k == K_P2) { mo_wpm = k == K_P2 ? (mo_wpm < 30 ? mo_wpm + 1 : 30) : (mo_wpm > 5 ? mo_wpm - 1 : 5); morse_draw(0); return; }
	if (k == K_OK && mo_n) { morse_send(mo_txt, 0); return; }
	if (k == K_HASH && mo_n) { morse_send(mo_txt, 1); morse_draw(1); return; }
	if (k == K_STAR) {			// practice: listen first, then * again shows them
		if (mo_quiz[0] && !mo_show) { mo_show = 1; morse_draw(0); return; }
		for (int i = 0; i < 5; i++) mo_quiz[i] = (char)('A' + (board_ticks() >> (3 + i * 3)) % 26);
		mo_quiz[5] = 0; mo_show = 0; morse_draw(0);
		char g[12]; int n = 0; for (int i = 0; i < 5; i++) { g[n++] = mo_quiz[i]; } g[n] = 0;
		morse_send(g, 0);
		return;
	}
}
static int morse_back(void) { if (!mo_n) return 0; mo_txt[--mo_n] = 0; morse_draw(0); return 1; }
