/* Mon OS v0.3 - runs from RAM on the ATJ2127 player.
 * Home: carousel of apps. ‹ › browse, play opens, M back.
 * In games the wheel is a d-pad (M up, play down) and holding M quits.
 */
#include "gfx.h"

static struct { void *addr; unsigned size; } ret;
static char result[] = "bye";

/* ---------- theme ---------- */

typedef struct { const char *name; uint16_t top, bot, accent; } theme_t;
static const theme_t themes[] = {
	{ "Nuit",     RGB(22, 20, 48), RGB(6, 6, 16),   RGB(124, 92, 255) },
	{ "Océan",    RGB(8, 36, 56),  RGB(2, 8, 18),   RGB(40, 190, 255) },
	{ "Aurore",   RGB(56, 18, 40), RGB(14, 4, 14),  RGB(255, 110, 150) },
	{ "Forêt",    RGB(10, 40, 28), RGB(2, 10, 8),   RGB(60, 220, 140) },
	{ "Graphite", RGB(38, 38, 42), RGB(10, 10, 12), RGB(230, 230, 236) },
};
#define NTHEMES ((int)(sizeof(themes) / sizeof(themes[0])))
static int theme, no_anim;
#define T (&themes[theme])

#define C_TEXT  RGB(240, 240, 250)
#define C_DIM   RGB(140, 140, 170)
#define C_WHITE RGB(255, 255, 255)
#define C_BLACK RGB(0, 0, 0)

/* ---------- time ---------- */

static uint32_t tpm;                 /* CP0 count ticks per ms, 0 = unknown */
static uint32_t ms_acc, ms_rem, ms_lastc;
static int rtc_ok;

static uint32_t now_ms(void) {
	if (!tpm) return ms_acc;
	uint32_t c = cycles(), d = c - ms_lastc + ms_rem;
	ms_lastc = c;
	ms_acc += d / tpm;
	ms_rem = d % tpm;
	return ms_acc;
}

static void sleep_ms(unsigned n) {
	delay_ms(n);
	if (!tpm) ms_acc += n * 3 / 2;   /* delay_ms(10) is ~15 ms */
}

static void calibrate(void) {
	uint32_t c0 = cycles();
	delay_ms(60);
	uint32_t c1 = cycles();
	tpm = (c1 != c0) ? (c1 - c0) / 90 : 0;

	rtc_t a, b;
	rtc_read(&a);
	if (a.h > 23 || a.m > 59 || a.s > 59 || a.mon < 1 || a.mon > 12 || a.day < 1) { ms_lastc = cycles(); return; }
	for (int i = 0; i < 900; i++) {
		rtc_read(&b);
		if (b.s != a.s) { rtc_ok = 1; break; }
		delay_ms(1);
	}
	if (!rtc_ok || !tpm) { ms_lastc = cycles(); return; }
	uint32_t e1 = cycles();
	a = b;
	for (int i = 0; i < 900; i++) {
		rtc_read(&b);
		if (b.s != a.s) { tpm = (cycles() - e1) / 1000; break; }
		delay_ms(1);
	}
	ms_lastc = cycles();
}

/* ---------- input ---------- */

static unsigned kq;                  /* presses not consumed yet */
static uint32_t last_input, m_since;
static int quit;

static void poll(void) {
	unsigned p = keys_pressed();
	uint32_t t = now_ms();
	if (p) { kq |= p; last_input = t; }
	if (!(keys_down & KEY_M)) m_since = t;
}
static unsigned take(void) { unsigned k = kq; kq = 0; return k; }
static int m_held(unsigned ms) { return (keys_down & KEY_M) && now_ms() - m_since >= ms; }
static int idle_out(void) { return now_ms() - last_input > 180000; }

/* poll keys until the given time (ms since boot) */
static void wait_until(uint32_t t) {
	do { poll(); sleep_ms(4); } while ((int32_t)(now_ms() - t) < 0);
}

/* wait for a press, at most ms; 0 on timeout */
static unsigned wait_key(unsigned ms) {
	uint32_t end = now_ms() + ms;
	for (;;) {
		poll();
		if (kq) return take();
		if ((int32_t)(now_ms() - end) >= 0) return 0;
		sleep_ms(4);
	}
}

/* ---------- small helpers ---------- */

static char *put_int(char *o, int v, int digits) {
	char t[12]; int n = 0;
	if (v < 0) { *o++ = '-'; v = -v; }
	do { t[n++] = '0' + v % 10; v /= 10; } while (v || n < digits);
	while (n) *o++ = t[--n];
	*o = 0;
	return o;
}
static char *put_str(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }

/* ---------- chrome ---------- */

static void background(void) {
	fb_vgrad(0, 0, LCD_W, LCD_H, T->top, T->bot);
	fb_rrect(70, -40, 100, 90, 45, T->accent, 26);
	fb_rrect(90, -20, 60, 50, 25, T->accent, 18);
}

static void battery_icon(int x, int y) {
	int p = bat_percent();
	uint16_t c = p > 50 ? RGB(80, 220, 120) : p > 20 ? RGB(250, 200, 60) : RGB(255, 80, 80);
	fb_rrect(x, y, 17, 8, 2, C_WHITE, 70);
	fb_rect(x + 17, y + 2, 2, 4, C_WHITE, 110);
	int w = 15 * p / 100; if (w < 2) w = 2;
	fb_rrect(x + 1, y + 1, w, 6, 2, c, 255);
}

static void status_bar(const char *right) {
	char buf[12];
	if (rtc_ok) {
		rtc_t t; rtc_read(&t);
		char *o = put_int(buf, t.h, 2); *o++ = ':'; put_int(o, t.m, 2);
	} else put_str(buf, "Mon OS");
	fb_text(&f_small, 6, 11, buf, C_TEXT, 220);
	battery_icon(LCD_W - 25, 4);
	if (right) fb_text(&f_small, LCD_W - 30 - text_w(&f_small, right), 11, right, C_DIM, 255);
}

static void header(const char *title) {
	background();
	fb_rrect(6, 8, 4, 14, 2, T->accent, 255);
	fb_text(&f_title, 14, 20, title, C_TEXT, 255);
	battery_icon(LCD_W - 25, 10);
}

static void hint(const char *s) { fb_text_center(&f_small, LCD_W / 2, 156, s, C_DIM, 220); }

/* translucent card over the current frame */
static void overlay(const char *title, const char *l1, const char *l2) {
	fb_rect(0, 0, LCD_W, LCD_H, C_BLACK, 110);
	fb_shadow(12, 48, 104, 64, 16, 140);
	fb_rrect2(12, 48, 104, 64, 16, T->top, T->bot, 245);
	fb_rrect(20, 48, 88, 3, 1, T->accent, 255);
	fb_text_center(&f_title, 64, 70, title, C_TEXT, 255);
	fb_text_center(&f_small, 64, 86, l1, C_DIM, 255);
	fb_text_center(&f_small, 64, 100, l2, C_DIM, 255);
	fb_flush();
}

/* ---------- apps ---------- */

typedef struct {
	const char *name, *sub;
	const icon_t *icon;
	uint16_t top, bot;
	void (*run)(void);
} app_t;

static void app_music(void), app_clock(void), app_chrono(void), app_snake(void), app_2048(void),
	app_bricks(void), app_lamp(void), app_plasma(void), app_colors(void), app_keys(void),
	app_system(void), app_settings(void), app_quit(void);

static const app_t apps[] = {
	{ "Musique",       "Lecteur audio",         &ic_note,    RGB(255, 94, 156), RGB(140, 60, 255), app_music },
	{ "Horloge",       "Heure et date",         &ic_clock,   RGB(90, 200, 255), RGB(40, 90, 230),  app_clock },
	{ "Chrono",        "Chronomètre et tours",  &ic_timer,   RGB(255, 170, 70), RGB(240, 80, 60),  app_chrono },
	{ "Snake",         "Le serpent affamé",     &ic_snake,   RGB(120, 240, 120), RGB(20, 150, 100), app_snake },
	{ "2048",          "Fusionne les tuiles",   &ic_grid,    RGB(255, 210, 90), RGB(240, 130, 40), app_2048 },
	{ "Casse-briques", "Vise juste",            &ic_bricks,  RGB(255, 110, 110), RGB(170, 40, 120), app_bricks },
	{ "Lampe",         "Éclaire la pièce",      &ic_bulb,    RGB(255, 240, 160), RGB(250, 170, 60), app_lamp },
	{ "Démo",          "Plasma animé",          &ic_spark,   RGB(200, 120, 255), RGB(60, 80, 240),  app_plasma },
	{ "Couleurs",      "Nuancier",              &ic_palette, RGB(255, 186, 60), RGB(255, 84, 84),  app_colors },
	{ "Touches",       "Tester les boutons",    &ic_keys,    RGB(60, 230, 170), RGB(20, 140, 200), app_keys },
	{ "Système",       "Batterie, processeur",  &ic_info,    RGB(120, 180, 255), RGB(70, 70, 230), app_system },
	{ "Réglages",      "Thème, animations",     &ic_gear,    RGB(170, 170, 190), RGB(80, 80, 100), app_settings },
	{ "Quitter",       "Retour au PC",          &ic_power,   RGB(255, 120, 90), RGB(200, 40, 70),  app_quit },
};
#define NAPPS ((int)(sizeof(apps) / sizeof(apps[0])))

/* ---------- home carousel ---------- */

#define CARD_W 76
#define CARD_H 76
#define CARD_Y 24
#define SPACING 90

static void draw_card(const app_t *a, int cx, unsigned alpha, int shadow) {
	int x = cx - CARD_W / 2;
	if (x > LCD_W || x + CARD_W < 0) return;
	if (shadow) fb_shadow(x, CARD_Y, CARD_W, CARD_H, 20, 120);
	fb_rrect2(x, CARD_Y, CARD_W, CARD_H, 20, a->top, a->bot, alpha);
	fb_rrect(x + 3, CARD_Y + 3, CARD_W - 6, CARD_H / 2 - 4, 17, C_WHITE, alpha / 9);
	fb_icon(a->icon, cx - a->icon->w / 2, CARD_Y + (CARD_H - a->icon->h) / 2, C_WHITE, alpha);
}

static void draw_dots(int sel) {
	int x = LCD_W / 2 - ((NAPPS - 1) * 6 + 10) / 2;
	for (int i = 0; i < NAPPS; i++) {
		if (i == sel) { fb_rrect(x, 150, 10, 4, 2, T->accent, 255); x += 12; }
		else { fb_rrect(x, 150, 4, 4, 2, C_DIM, 140); x += 6; }
	}
}

static void draw_home(int sel, int off, unsigned text_a) {
	char page[8];
	char *o = put_int(page, sel + 1, 1); *o++ = '/'; put_int(o, NAPPS, 1);
	background();
	status_bar(page);
	for (int d = -2; d <= 2; d++) {
		int i = (sel + d + NAPPS) % NAPPS;
		int cx = LCD_W / 2 + d * SPACING + off;
		int dist = cx - LCD_W / 2; if (dist < 0) dist = -dist;
		unsigned a = dist >= SPACING ? 90 : 255 - (165 * dist / SPACING);
		draw_card(&apps[i], cx, a, dist < SPACING / 2);
	}
	fb_text_center(&f_title, LCD_W / 2, 122, apps[sel].name, C_TEXT, text_a);
	fb_text_center(&f_small, LCD_W / 2, 138, apps[sel].sub, C_DIM, text_a);
	draw_dots(sel);
}

static const uint8_t ease[] = { 18, 40, 60, 76, 88, 96, 100 };

static void slide(int from, int dir) {
	int to = (from + dir + NAPPS) % NAPPS;
	if (!no_anim)
		for (unsigned f = 0; f + 1 < sizeof(ease); f++) {
			int e = ease[f], off = -dir * SPACING * e / 100;
			int s = e < 50 ? from : to, o = e < 50 ? off : off + dir * SPACING;
			int ta = e < 50 ? 255 - e * 5 : (e - 50) * 5;
			draw_home(s, o, ta > 255 ? 255 : ta);
			fb_flush();
		}
	draw_home(to, 0, 255);
	fb_flush();
}

/* ---------- Musique ---------- */

static void app_music(void) {
	const app_t *a = &apps[0];
	for (unsigned t = 0; !idle_out(); t++) {
		header("Musique");
		fb_shadow(24, 32, 80, 80, 22, 120);
		fb_rrect2(24, 32, 80, 80, 22, a->top, a->bot, 255);
		fb_rrect(27, 35, 74, 36, 19, C_WHITE, 26);
		fb_icon(&ic_note, 46, 54, C_WHITE, 255);
		for (int b = 0; b < 11; b++) {
			int ph = (int)((t * 7 + b * 23 + (b * b * 5)) % 40);
			int h = 3 + (ph < 20 ? ph : 40 - ph) / 2;
			fb_rrect(21 + b * 8, 138 - h, 5, h, 2, lerp565(a->top, a->bot, b, 10), 230);
		}
		fb_text_center(&f_small, 64, 152, "Lecteur audio bientôt", C_DIM, 255);
		fb_flush();
		wait_until(now_ms() + 30);
		if (take() & KEY_M) return;
	}
}

/* ---------- Horloge ---------- */

static const char *const days[] = { "dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi" };
static const char *const months[] = { "janvier", "février", "mars", "avril", "mai", "juin", "juillet",
	"août", "septembre", "octobre", "novembre", "décembre" };

static int weekday(int y, int m, int d) {
	static const uint8_t t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
	if (m < 3) y--;
	return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static void app_clock(void) {
	int last = -1;
	while (!idle_out()) {
		rtc_t t; rtc_read(&t);
		if (t.s != last) {
			char buf[40], *o;
			last = t.s;
			header("Horloge");
			if (rtc_ok) {
				o = put_int(buf, t.h, 2); *o++ = ':'; put_int(o, t.m, 2);
				fb_text_center(&f_huge, 64, 80, buf, C_TEXT, 255);
				fb_rrect(14, 92, 100, 6, 3, C_WHITE, 30);
				int w = 6 + 94 * t.s / 59;
				fb_hgrad(14, 92, w, 6, apps[1].top, apps[1].bot, 255);
				fb_disc(14 + w - 3, 95, 4, C_WHITE, 255);
				o = put_str(buf, days[weekday(t.year, t.mon, t.day)]);
				*o++ = ' '; o = put_int(o, t.day, 1); *o++ = ' '; put_str(o, months[t.mon - 1]);
				fb_text_center(&f_body, 64, 122, buf, C_TEXT, 255);
				put_int(buf, t.year, 4);
				fb_text_center(&f_small, 64, 136, buf, C_DIM, 255);
			} else {
				fb_text_center(&f_huge, 64, 80, "--:--", C_DIM, 255);
				fb_text_center(&f_body, 64, 112, "Horloge non réglée", C_TEXT, 255);
				fb_text_center(&f_small, 64, 126, "règle-la avec le firmware", C_DIM, 255);
			}
			hint("M retour");
			fb_flush();
		}
		wait_until(now_ms() + 100);
		if (take() & KEY_M) return;
	}
}

/* ---------- Chrono ---------- */

static void fmt_time(char *o, uint32_t ms, int cs) {
	uint32_t s = ms / 1000;
	o = put_int(o, s / 60, 2); *o++ = ':'; o = put_int(o, s % 60, 2);
	if (cs) { *o++ = '.'; put_int(o, (ms / 10) % 100, 2); }
}

static void app_chrono(void) {
	uint32_t acc = 0, start = 0, laps[3] = { 0 };
	int running = 0, nlaps = 0;
	while (!idle_out()) {
		uint32_t t = acc + (running ? now_ms() - start : 0);
		char mm[12], cc[6], buf[24];
		header("Chrono");
		fmt_time(mm, t, 0);
		cc[0] = '.'; put_int(cc + 1, (t / 10) % 100, 2);
		int w1 = text_w(&f_huge, mm), w2 = text_w(&f_title, cc), x = 64 - (w1 + w2) / 2;
		x = fb_text(&f_huge, x, 76, mm, running ? C_TEXT : C_DIM, 255);
		fb_text(&f_title, x, 76, cc, apps[2].top, 255);
		int phase = (t / 50) % 20;
		for (int i = 0; i < 20; i++) {
			int d = (phase - i + 20) % 20;
			fb_rrect(14 + i * 5, 86, 3, 3, 1, apps[2].top, d < 6 && running ? 255 - d * 40 : 40);
		}
		for (int i = 0; i < nlaps && i < 3; i++) {
			char *o = put_str(buf, "Tour "); put_int(o, nlaps - i, 1);
			fb_rrect(14, 96 + i * 16, 100, 14, 6, C_WHITE, 16);
			fb_text(&f_small, 20, 106 + i * 16, buf, C_DIM, 255);
			fmt_time(buf, laps[i], 1);
			fb_text(&f_small, 108 - text_w(&f_small, buf), 106 + i * 16, buf, C_TEXT, 255);
		}
		hint(running ? "play pause · › tour" : t ? "play reprendre · › zéro" : "play pour démarrer");
		fb_flush();
		wait_until(now_ms() + (running ? 30 : 60));
		unsigned k = take();
		if (k & KEY_M) return;
		if (k & KEY_PLAY) {
			if (running) acc += now_ms() - start; else start = now_ms();
			running = !running;
		}
		if (k & KEY_RIGHT) {
			if (running) { laps[2] = laps[1]; laps[1] = laps[0]; laps[0] = t; nlaps++; }
			else { acc = 0; nlaps = 0; }
		}
	}
}

/* ---------- games: shared ---------- */

static int best_snake, best_2048, best_bricks;

static unsigned dpad(unsigned k) {   /* -> 0 up 1 right 2 down 3 left, 4 none */
	if (k & KEY_M) return 0;
	if (k & KEY_RIGHT) return 1;
	if (k & KEY_PLAY) return 2;
	if (k & KEY_LEFT) return 3;
	return 4;
}
static const int8_t DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };

static int game_over(const char *title, int score, int *best) {
	char l1[32], *o;
	if (score > *best) *best = score;
	o = put_str(l1, "Score "); o = put_int(o, score, 1);
	o = put_str(o, " · Record "); put_int(o, *best, 1);
	overlay(title, l1, "play rejouer · M quitter");
	sleep_ms(300);
	take();
	for (;;) {
		unsigned k = wait_key(180000);
		if (!k || (k & KEY_M)) return 0;
		if (k & KEY_PLAY) return 1;
	}
}

static void game_top(const char *name, int score, uint16_t c) {
	char buf[12];
	fb_vgrad(0, 0, LCD_W, LCD_H, T->top, T->bot);
	fb_text(&f_title, 6, 18, name, C_TEXT, 255);
	put_int(buf, score, 1);
	fb_text(&f_title, LCD_W - 6 - text_w(&f_title, buf), 18, buf, c, 255);
}

/* ---------- Snake ---------- */

#define SN_C 8
#define SN_W 16
#define SN_H 16
#define SN_Y 26
#define SN_N (SN_W * SN_H)
static uint8_t snx[SN_N], sny[SN_N];

static void app_snake(void) {
again:;
	int head, len = 3, dir = 1, next = 1, score = 0, fx = 11, fy = 8;
	unsigned step = 170;
	for (int i = 0; i < len; i++) { snx[i] = 3 + i; sny[i] = 8; }
	head = len - 1;
	take();
	uint32_t t = now_ms();
	for (;;) {
		game_top("Snake", score, apps[3].top);
		fb_rrect(0, SN_Y - 2, LCD_W, SN_H * SN_C + 4, 6, C_BLACK, 70);
		for (int y = 0; y < SN_H; y++)
			for (int x = 0; x < SN_W; x++) px(x * SN_C + 4, SN_Y + y * SN_C + 4, C_WHITE, 30);
		fb_disc(fx * SN_C + 4, SN_Y + fy * SN_C + 4, 6, RGB(255, 80, 110), 50);
		fb_disc(fx * SN_C + 4, SN_Y + fy * SN_C + 4, 3, RGB(255, 80, 110), 255);
		for (int i = len - 1; i >= 0; i--) {
			int k = (head - i + SN_N) % SN_N;
			int x = snx[k] * SN_C, y = SN_Y + sny[k] * SN_C;
			uint16_t c = lerp565(apps[3].top, apps[3].bot, i, len);
			if (i == 0) {
				fb_rrect(x, y, 8, 8, 3, c, 255);
				px(x + 2 + DX[dir] * 2 + (DY[dir] ? 0 : 0), y + 2 + DY[dir] * 2, C_BLACK, 255);
				px(x + 5 + DX[dir] * 0, y + 5 + DY[dir] * 0, C_BLACK, 255);
			} else fb_rrect(x + 1, y + 1, 6, 6, 2, c, 255);
		}
		fb_flush();
		t += step;
		while ((int32_t)(now_ms() - t) < 0) {
			poll();
			unsigned d = dpad(take());
			if (d < 4 && d != (unsigned)((dir + 2) % 4)) next = d;
			if (m_held(800) || idle_out()) return;
			sleep_ms(4);
		}
		if ((int32_t)(now_ms() - t) > 200) t = now_ms();
		dir = next;
		int nx = snx[head] + DX[dir], ny = sny[head] + DY[dir];
		int dead = nx < 0 || ny < 0 || nx >= SN_W || ny >= SN_H;
		for (int i = 0; i < len - 1 && !dead; i++) {
			int k = (head - i + SN_N) % SN_N;
			if (snx[k] == nx && sny[k] == ny) dead = 1;
		}
		if (dead) {
			if (game_over("Perdu !", score, &best_snake)) goto again;
			return;
		}
		head = (head + 1) % SN_N;
		snx[head] = nx; sny[head] = ny;
		if (nx == fx && ny == fy) {
			len++; score++;
			if (step > 80) step -= 6;
			for (int tries = 0; tries < 500; tries++) {
				fx = rng() % SN_W; fy = rng() % SN_H;
				int hit = 0;
				for (int i = 0; i < len && !hit; i++) {
					int k = (head - i + SN_N) % SN_N;
					hit = snx[k] == fx && sny[k] == fy;
				}
				if (!hit) break;
			}
		}
	}
}

/* ---------- 2048 ---------- */

static uint8_t bd[16];
static int score2048;

static int cell(int dir, int line, int i) {
	switch (dir) {
	case 0: return i * 4 + line;            /* up */
	case 1: return line * 4 + (3 - i);      /* right */
	case 2: return (3 - i) * 4 + line;      /* down */
	default: return line * 4 + i;           /* left */
	}
}

static int move2048(int dir) {
	int moved = 0;
	for (int l = 0; l < 4; l++) {
		uint8_t v[4], o[4] = { 0 }, r[4] = { 0 };
		int n = 0, m = 0;
		for (int i = 0; i < 4; i++) { v[i] = bd[cell(dir, l, i)]; if (v[i]) o[n++] = v[i]; }
		for (int i = 0; i < n; i++) {
			if (i + 1 < n && o[i] == o[i + 1]) { r[m++] = o[i] + 1; score2048 += 1 << (o[i] + 1); i++; }
			else r[m++] = o[i];
		}
		for (int i = 0; i < 4; i++) { if (r[i] != v[i]) moved = 1; bd[cell(dir, l, i)] = r[i]; }
	}
	return moved;
}

static int spawn2048(void) {
	int e[16], n = 0;
	for (int i = 0; i < 16; i++) if (!bd[i]) e[n++] = i;
	if (!n) return -1;
	int i = e[rng() % n];
	bd[i] = (rng() % 10) ? 1 : 2;
	return i;
}

static int can_move(void) {
	for (int i = 0; i < 16; i++) {
		if (!bd[i]) return 1;
		if ((i % 4) < 3 && bd[i] == bd[i + 1]) return 1;
		if (i < 12 && bd[i] == bd[i + 4]) return 1;
	}
	return 0;
}

static void draw2048(int pop, int psize) {
	static const uint16_t hue[] = { 0, 40, 30, 28, 18, 8, 355, 50, 46, 42, 38, 34, 280, 260, 240 };
	char buf[12];
	game_top("2048", score2048, apps[4].top);
	fb_rrect(2, 28, 124, 124, 10, C_BLACK, 80);
	for (int i = 0; i < 16; i++) {
		int x = 6 + (i % 4) * 30, y = 32 + (i / 4) * 30, s = 26;
		if (!bd[i]) { fb_rrect(x, y, s, s, 7, C_WHITE, 18); continue; }
		if (i == pop) { x += (26 - psize) / 2; y += (26 - psize) / 2; s = psize; }
		int e = bd[i] < 15 ? bd[i] : 14;
		uint16_t c1 = e <= 2 ? RGB(240, 235, 225) : hsv(hue[e], 170 + e * 5, 255);
		uint16_t c2 = e <= 2 ? RGB(215, 205, 190) : hsv(hue[e] + 10, 220, 220);
		fb_rrect2(x, y, s, s, s < 20 ? 4 : 7, c1, c2, 255);
		if (s < 20) continue;
		put_int(buf, 1 << bd[i], 1);
		const font_t *f = bd[i] >= 10 ? &f_small : bd[i] >= 7 ? &f_body : &f_title;
		fb_text_center(f, x + 13, y + 13 + f->ascent / 2 - 1, buf, e <= 2 ? RGB(90, 80, 70) : C_WHITE, 255);
	}
	fb_flush();
}

static void app_2048(void) {
again:
	memset(bd, 0, sizeof(bd));
	score2048 = 0;
	spawn2048(); spawn2048();
	int won = 0;
	draw2048(-1, 0);
	take();
	for (;;) {
		poll();
		if (m_held(800) || idle_out()) { if (score2048 > best_2048) best_2048 = score2048; return; }
		unsigned d = dpad(take());
		if (d < 4 && move2048(d)) {
			int p = spawn2048();
			if (!no_anim) { draw2048(p, 10); draw2048(p, 18); }
			draw2048(-1, 0);
			for (int i = 0; i < 16; i++)
				if (bd[i] == 11 && !won) {
					won = 1;
					overlay("2048 !", "Bravo, c'est gagné", "une touche pour continuer");
					take(); wait_key(180000); draw2048(-1, 0);
				}
			if (!can_move()) {
				if (game_over("Bloqué !", score2048, &best_2048)) goto again;
				return;
			}
		}
		sleep_ms(4);
	}
}

/* ---------- Casse-briques ---------- */

#define BR_COLS 7
#define BR_ROWS 5
static uint8_t bricks[BR_ROWS * BR_COLS];

static void app_bricks(void) {
	int lives, score, level, left, padx, padw = 26, bx, by, vx, vy, stuck;
	uint32_t last;
again:
	lives = 3; score = 0; level = 0;
next_level:
	memset(bricks, 1, sizeof(bricks));
	left = BR_ROWS * BR_COLS;
	padx = 51; bx = by = vx = vy = 0; stuck = 1;   /* ball in 1/16 px, speed in 1/16 px per s */
	last = now_ms();
	take();
	for (;;) {
		uint32_t t = now_ms(), dt = t - last;
		last = t;
		if (dt > 60) dt = 60;
		poll();
		unsigned k = take();
		if (m_held(800) || idle_out()) { if (score > best_bricks) best_bricks = score; return; }
		int sp = (int)dt * 110 / 1000 + 1;
		if (keys_down & KEY_LEFT) padx -= sp;
		if (keys_down & KEY_RIGHT) padx += sp;
		if (padx < 0) padx = 0;
		if (padx > LCD_W - padw) padx = LCD_W - padw;
		if (stuck) {
			bx = (padx + padw / 2) * 16; by = 146 * 16;
			if (k & KEY_PLAY) {
				int speed = 75 + level * 12;
				vx = (rng() & 1 ? 1 : -1) * speed * 8; vy = -speed * 16;
				stuck = 0;
			}
		} else {
			int steps = 1 + (int)dt / 8;
			for (int s = 0; s < steps; s++) {
				bx += vx * (int)dt / 1000 / steps;
				by += vy * (int)dt / 1000 / steps;
				int x = bx / 16, y = by / 16;
				if (x < 2) { bx = 2 * 16; vx = -vx; }
				if (x > LCD_W - 3) { bx = (LCD_W - 3) * 16; vx = -vx; }
				if (y < 18) { by = 18 * 16; vy = -vy; }
				if (vy > 0 && y >= 147 && y <= 152 && x >= padx - 2 && x <= padx + padw + 2) {
					int rel = (x - padx) * 2 - padw;
					int speed = 75 + level * 12 + score / 4;
					if (speed > 150) speed = 150;
					vx = speed * 16 * rel / padw;
					vy = -speed * 16;
					by = 146 * 16;
				}
				int c = (x - 1) / 18, r = (y - 20) / 8;
				if (y >= 20 && r < BR_ROWS && c >= 0 && c < BR_COLS && bricks[r * BR_COLS + c]) {
					bricks[r * BR_COLS + c] = 0;
					vy = -vy; score++; left--;
				}
			}
			if (by / 16 > LCD_H) {
				if (--lives <= 0) {
					if (game_over("Perdu !", score, &best_bricks)) goto again;
					return;
				}
				stuck = 1;
			}
			if (!left) { level++; goto next_level; }
		}
		char buf[12]; put_int(buf, score, 1);
		fb_vgrad(0, 0, LCD_W, LCD_H, T->top, T->bot);
		fb_text(&f_small, 4, 11, buf, C_TEXT, 255);
		for (int i = 0; i < lives; i++) fb_disc(LCD_W - 8 - i * 9, 7, 3, RGB(255, 90, 110), 255);
		for (int r = 0; r < BR_ROWS; r++)
			for (int c = 0; c < BR_COLS; c++)
				if (bricks[r * BR_COLS + c]) {
					uint16_t c1 = hsv(r * 40 + level * 60, 180, 255), c2 = hsv(r * 40 + level * 60 + 15, 220, 200);
					fb_rrect2(2 + c * 18, 20 + r * 8, 16, 6, 2, c1, c2, 255);
				}
		fb_rrect2(padx, 150, padw, 5, 2, C_WHITE, apps[5].top, 255);
		fb_disc(bx / 16, by / 16, 4, C_WHITE, 60);
		fb_disc(bx / 16, by / 16, 2, C_WHITE, 255);
		if (stuck) fb_text_center(&f_small, 64, 120, "play pour lancer", C_DIM, 220);
		fb_flush();
	}
}

/* ---------- Lampe ---------- */

static void app_lamp(void) {
	static const char *const names[] = { "Blanc", "Chaud", "Nuit", "Ambiance" };
	static const uint16_t cols[] = { RGB(255, 255, 255), RGB(255, 200, 140), RGB(200, 0, 0), 0 };
	int mode = 0;
	uint32_t shown = now_ms();
	for (unsigned t = 0; !idle_out(); t++) {
		uint16_t c = mode == 3 ? hsv(t * 3, 200, 255) : cols[mode];
		fb_rect(0, 0, LCD_W, LCD_H, c, 255);
		uint32_t age = now_ms() - shown;
		if (age < 1500) {
			unsigned a = age < 1000 ? 255 : 255 - (age - 1000) * 255 / 500;
			int w = text_w(&f_body, names[mode]) + 20;
			fb_rrect(64 - w / 2, 136, w, 18, 9, C_BLACK, a / 2);
			fb_text_center(&f_body, 64, 149, names[mode], C_WHITE, a);
		}
		fb_flush();
		wait_until(now_ms() + (mode == 3 ? 20 : 60));
		unsigned k = take();
		if (k & KEY_M) return;
		if (k & (KEY_RIGHT | KEY_PLAY)) { mode = (mode + 1) % 4; shown = now_ms(); }
		if (k & KEY_LEFT) { mode = (mode + 3) % 4; shown = now_ms(); }
	}
}

/* ---------- Démo (plasma) ---------- */

static int8_t sintab[256];
static uint16_t pal[256];

static void build_sin(void) {
	int x = 127 << 16, y = 0;                        /* rotate a vector by 2pi/256, amplitude 127 in Q16 */
	for (int i = 0; i < 256; i++) {
		sintab[i] = (int8_t)(y >> 16);
		int nx = x - (int)(((long long)y * 804) >> 15);
		int ny = y + (int)(((long long)nx * 804) >> 15);
		x = nx; y = ny;
	}
}

static void app_plasma(void) {
	int style = 0;
	build_sin();
	uint32_t shown = now_ms();
	for (unsigned t = 0; !idle_out(); t++) {
		for (int i = 0; i < 256; i++) {
			int s = sintab[(i + t) & 255];
			switch (style) {
			case 0: pal[i] = hsv(i * 360 / 256 + t, 200, 200 + s / 3); break;
			case 1: pal[i] = hsv(200 + s / 3, 220, 120 + (sintab[(i * 2) & 255] + 128) / 2); break;
			default: pal[i] = hsv(330 + s / 4, 200, 100 + (sintab[(i * 3 + t) & 255] + 128) * 155 / 256); break;
			}
		}
		for (int y = 0; y < LCD_H / 2; y++) {
			uint16_t *rowp = &fb[(y * 2) * LCD_W];
			int a = sintab[(y * 4 - t * 2) & 255];
			for (int x = 0; x < LCD_W / 2; x++) {
				int v = sintab[(x * 5 + t * 3) & 255] + a + sintab[((x + y) * 3 + t) & 255]
					+ sintab[(sintab[(x * 2 + t) & 255] + y * 3) & 255];
				uint16_t c = pal[(v >> 1) & 255];
				rowp[x * 2] = c; rowp[x * 2 + 1] = c;
				rowp[LCD_W + x * 2] = c; rowp[LCD_W + x * 2 + 1] = c;
			}
		}
		uint32_t age = now_ms() - shown;
		if (age < 2000) {
			unsigned al = age < 1500 ? 255 : 255 - (age - 1500) * 255 / 500;
			fb_rrect(34, 136, 60, 18, 9, C_BLACK, al / 2);
			fb_text_center(&f_body, 64, 149, "‹ style ›", C_WHITE, al);
		}
		fb_flush();
		poll();
		unsigned k = take();
		if (k & KEY_M) return;
		if (k & (KEY_RIGHT | KEY_PLAY)) { style = (style + 1) % 3; shown = now_ms(); }
		if (k & KEY_LEFT) { style = (style + 2) % 3; shown = now_ms(); }
	}
}

/* ---------- Couleurs ---------- */

static void app_colors(void) {
	int hue = 0;
	static const char hx[] = "0123456789ABCDEF";
	for (;;) {
		uint16_t c = hsv(hue, 210, 255), c2 = hsv(hue + 40, 230, 200);
		header("Couleurs");
		fb_shadow(14, 32, 100, 70, 18, 140);
		fb_rrect2(14, 32, 100, 70, 18, c, c2, 255);
		fb_rrect(17, 35, 94, 30, 15, C_WHITE, 30);
		char code[8] = "#";
		unsigned v[3] = { (c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3 };
		for (int i = 0; i < 3; i++) { code[1 + 2 * i] = hx[v[i] >> 4]; code[2 + 2 * i] = hx[v[i] & 15]; }
		code[7] = 0;
		fb_text_center(&f_title, 64, 122, code, C_TEXT, 255);
		for (int i = 0; i < 108; i++) fb_rect(10 + i, 134, 1, 8, hsv(i * 360 / 108, 210, 255), 255);
		fb_rrect(10 + hue * 108 / 360 - 3, 131, 6, 14, 3, C_WHITE, 255);
		hint("‹ › teinte · M retour");
		fb_flush();
		unsigned k = wait_key(180000);
		if (!k || (k & KEY_M)) return;
		if (k & KEY_RIGHT) hue = (hue + 20) % 360;
		if (k & KEY_LEFT) hue = (hue + 340) % 360;
	}
}

/* ---------- Touches ---------- */

static void app_keys(void) {
	unsigned last = ~0u, count = 0;
	uint32_t hold = 0;
	while (!idle_out()) {
		unsigned raw = keys_raw();
		if (raw != last) {
			if (raw & ~last) count++;
			header("Touches");
			int cx = 64, cy = 82;
			fb_disc(cx, cy, 44, RGB(46, 46, 66), 255);
			fb_disc(cx, cy, 43, RGB(30, 30, 46), 255);
			fb_disc(cx, cy, 15, RGB(46, 46, 66), 255);
			static const struct { unsigned k; int dx, dy; const char *l; } pos[4] = {
				{ KEY_M, 0, -30, "M" }, { KEY_LEFT, -30, 0, "‹" }, { KEY_RIGHT, 30, 0, "›" }, { KEY_PLAY, 0, 30, "II" },
			};
			for (int i = 0; i < 4; i++) {
				int on = (raw & pos[i].k) != 0;
				if (on) fb_disc(cx + pos[i].dx, cy + pos[i].dy, 11, apps[9].top, 255);
				fb_text_center(&f_body, cx + pos[i].dx, cy + pos[i].dy + 4, pos[i].l, on ? C_BLACK : C_DIM, 255);
			}
			int pon = (raw & KEY_POWER) != 0;
			fb_rrect(40, 133, 48, 12, 6, pon ? apps[9].top : RGB(46, 46, 66), 255);
			fb_text_center(&f_small, 64, 142, "POWER", pon ? C_BLACK : C_DIM, 255);
			char n[12]; put_int(n, count, 1);
			fb_text(&f_small, LCD_W - 30 - text_w(&f_small, n), 18, n, C_DIM, 255);
			hint("maintenir M pour sortir");
			fb_flush();
			last = raw;
		}
		if (raw) last_input = now_ms();
		if (raw & KEY_M) { if (!hold) hold = now_ms() | 1; else if (now_ms() - hold > 1000) { kq = 0; return; } }
		else hold = 0;
		sleep_ms(10);
	}
}

/* ---------- Système ---------- */

static void row(int y, const char *k, const char *v) {
	fb_rrect(6, y, LCD_W - 12, 23, 8, C_WHITE, 16);
	fb_text(&f_small, 12, y + 9, k, C_DIM, 255);
	fb_text(&f_body, 12, y + 20, v, C_TEXT, 255);
}

static void app_system(void) {
	while (!idle_out()) {
		char b[32], *o;
		header("Système");
		row(28, "PROCESSEUR", "ATJ2127 · MIPS32");
		if (tpm) { o = put_str(b, "~"); o = put_int(o, (tpm * 2 + 500) / 1000, 1); put_str(o, " MHz"); }
		else put_str(b, "inconnue");
		row(53, "FRÉQUENCE", b);
		int mv = bat_mv();
		o = put_int(b, mv / 1000, 1); *o++ = ','; o = put_int(o, (mv % 1000) / 10, 2);
		o = put_str(o, " V · "); o = put_int(o, bat_percent(), 1); put_str(o, " %");
		row(78, "BATTERIE", b);
		uint32_t s = now_ms() / 1000;
		o = put_int(b, s / 60, 1); o = put_str(o, " min "); o = put_int(o, s % 60, 2); put_str(o, " s");
		row(103, "ALLUMÉ DEPUIS", b);
		row(128, "SYSTÈME", "Mon OS 0.3 · RAM");
		fb_flush();
		unsigned k = wait_key(500);
		if (k & KEY_M) return;
	}
}

/* ---------- Réglages ---------- */

static void app_settings(void) {
	int sel = 0;
	for (;;) {
		header("Réglages");
		const char *lab[2] = { "Thème", "Animations" };
		const char *val[2] = { T->name, no_anim ? "Non" : "Oui" };
		for (int i = 0; i < 2; i++) {
			int y = 32 + i * 30;
			if (i == sel) {
				fb_shadow(6, y, LCD_W - 12, 26, 10, 100);
				fb_rrect2(6, y, LCD_W - 12, 26, 10, T->accent, lerp565(T->accent, C_BLACK, 1, 3), 255);
			} else fb_rrect(6, y, LCD_W - 12, 26, 10, C_WHITE, 16);
			uint16_t tc = (i == sel && theme == 4) ? C_BLACK : C_WHITE;
			fb_text(&f_body, 14, y + 17, lab[i], tc, 255);
			int w = text_w(&f_body, val[i]);
			fb_text(&f_body, LCD_W - 24 - w, y + 17, val[i], tc, i == sel ? 255 : 160);
			if (i == sel) {
				fb_text(&f_body, LCD_W - 34 - w, y + 17, "‹", tc, 200);
				fb_text(&f_body, LCD_W - 18, y + 17, "›", tc, 200);
			}
		}
		for (int i = 0; i < NTHEMES; i++) {
			int x = 14 + i * 21;
			fb_rrect2(x, 100, 16, 16, 8, themes[i].top, themes[i].accent, 255);
			if (i == theme) fb_rrect(x + 5, 120, 6, 3, 1, C_WHITE, 255);
		}
		hint("play choisir · ‹ › changer");
		fb_flush();
		unsigned k = wait_key(180000);
		if (!k || (k & KEY_M)) return;
		if (k & KEY_PLAY) sel ^= 1;
		int d = (k & KEY_RIGHT) ? 1 : (k & KEY_LEFT) ? -1 : 0;
		if (d && sel == 0) theme = (theme + d + NTHEMES) % NTHEMES;
		if (d && sel == 1) no_anim = !no_anim;
	}
}

static void app_quit(void) { quit = 1; }

/* ---------- splash + main ---------- */

static void splash_frame(unsigned a, int w, const char *msg) {
	background();
	fb_text_center(&f_big, 64, 78, "Mon OS", C_TEXT, a);
	fb_hgrad(64 - w / 2, 88, w, 3, apps[0].top, T->accent, 255);
	fb_text_center(&f_small, 64, 106, "ATJ2127 · v0.3", C_DIM, a);
	if (msg) fb_text_center(&f_small, 64, 150, msg, C_DIM, 160);
	fb_flush();
}

void *entry_main(void) {
#ifndef SIM
	extern char __bss_start[], __image_end[];
	memset(__bss_start, 0, __image_end - __bss_start);
#endif
	wd();
	lcd_init();
	keys_init();
	bat_init();
	for (int f = 0; f <= 10; f++) splash_frame(f * 25, f * 6, 0);
	splash_frame(255, 60, "démarrage…");
	calibrate();
	rng_state ^= cycles() | 1;
	last_input = now_ms();

	int sel = 0;
	draw_home(sel, 0, 255);
	fb_flush();
	uint32_t redraw = now_ms();
	while (!quit && !idle_out()) {
		unsigned k = wait_key(1000);
		if (!k) {                              /* refresh clock + battery */
			if (now_ms() - redraw > 10000) { draw_home(sel, 0, 255); fb_flush(); redraw = now_ms(); }
			continue;
		}
		if (k & (KEY_RIGHT | KEY_LEFT)) {
			int dir = (k & KEY_RIGHT) ? 1 : -1;
			slide(sel, dir);
			sel = (sel + dir + NAPPS) % NAPPS;
		} else if (k & KEY_PLAY) {
			apps[sel].run();
			take();
			if (!quit) { draw_home(sel, 0, 255); fb_flush(); }
		}
		redraw = now_ms();
	}
	background();
	fb_text_center(&f_title, 64, 84, "À bientôt", C_TEXT, 255);
	fb_flush();

	ret.addr = result;
	ret.size = sizeof(result);
	return &ret;
}
