/* Framebuffer graphics: RGB565 back buffer in RAM, anti-aliased text/icons,
 * gradients, rounded rectangles with smooth corners, alpha blending. */
#pragma once
#include "hw.h"
#include "gen/assets.h"

/* 0xbfc1a000..0xbfc24000 is free while a payload runs (adfus only uses it during transfers).
 * Keep away from 0xbfc34000..0xbfc38000: something (ROM/USB) writes there behind our back. */
#define FB_ADDR 0xbfc1a000u
#ifdef SIM
static uint16_t fb[LCD_W * LCD_H];
#else
static uint16_t *const fb = (uint16_t *)FB_ADDR;
#endif

/* ---------- colour ---------- */

static inline uint16_t blend(uint16_t bg, uint16_t fg, unsigned a /*0..255*/) {
	if (a >= 255) return fg;
	if (a == 0) return bg;
	unsigned rb = bg & 0xf81f, g = bg & 0x07e0;
	unsigned frb = fg & 0xf81f, fgg = fg & 0x07e0;
	unsigned a5 = (a + 4) >> 3;                       /* 0..32 */
	rb = (rb + (((frb - rb) * a5) >> 5)) & 0xf81f;
	g = (g + (((fgg - g) * a5) >> 5)) & 0x07e0;
	return rb | g;
}

static inline void px(int x, int y, uint16_t c, unsigned a) {
	if ((unsigned)x >= LCD_W || (unsigned)y >= LCD_H) return;
	uint16_t *p = &fb[y * LCD_W + x];
	*p = blend(*p, c, a);
}

static uint16_t lerp565(uint16_t a, uint16_t b, int t, int n) {
	return blend(a, b, n ? (unsigned)(t * 255 / n) : 0);
}

/* h: 0..359, s,v: 0..255 */
static uint16_t hsv(int h, int s, int v) {
	h %= 360; if (h < 0) h += 360;
	int region = h / 60, rem = (h - region * 60) * 255 / 60;
	int p = v * (255 - s) / 255, q = v * (255 - (s * rem) / 255) / 255;
	int t = v * (255 - (s * (255 - rem)) / 255) / 255;
	int r, g, b;
	switch (region) {
	case 0: r = v; g = t; b = p; break;
	case 1: r = q; g = v; b = p; break;
	case 2: r = p; g = v; b = t; break;
	case 3: r = p; g = q; b = v; break;
	case 4: r = t; g = p; b = v; break;
	default: r = v; g = p; b = q; break;
	}
	return RGB(r, g, b);
}

/* ---------- primitives ---------- */

static void fb_rect(int x, int y, int w, int h, uint16_t c, unsigned a) {
	int x1 = x + w, y1 = y + h;
	if (x < 0) x = 0; if (y < 0) y = 0;
	if (x1 > LCD_W) x1 = LCD_W; if (y1 > LCD_H) y1 = LCD_H;
	for (int j = y; j < y1; j++) {
		uint16_t *p = &fb[j * LCD_W];
		if (a >= 255) for (int i = x; i < x1; i++) p[i] = c;
		else for (int i = x; i < x1; i++) p[i] = blend(p[i], c, a);
	}
}

static void fb_vgrad(int x, int y, int w, int h, uint16_t top, uint16_t bot) {
	for (int j = 0; j < h; j++) fb_rect(x, y + j, w, 1, lerp565(top, bot, j, h - 1), 255);
}

static void fb_hgrad(int x, int y, int w, int h, uint16_t l, uint16_t r, unsigned a) {
	for (int i = 0; i < w; i++) fb_rect(x + i, y, 1, h, lerp565(l, r, i, w - 1), a);
}

static unsigned isqrt(unsigned v) {
	unsigned r = 0, b = 1u << 30;
	while (b > v) b >>= 2;
	while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
	return r;
}

/* per-row edge of a quarter circle, 4 sub-rows, in 1/8 px: pixel i is covered by
 * the sub-samples x >= edge[k]. Coverage 0..16. */
static void corner_row(int j, int r, int edge[4]) {
	int R2 = (r * 8) * (r * 8);
	for (int k = 0; k < 4; k++) {
		int dy = r * 8 - (j * 8 + k * 2 + 1);
		int rem = R2 - dy * dy;
		edge[k] = rem < 0 ? 1 << 20 : r * 8 - (int)isqrt(rem);
	}
}

static unsigned corner_cov(int i, const int edge[4]) {
	unsigned n = 0;
	for (int k = 0; k < 4; k++) {
		int t = edge[k] - i * 8 - 1;            /* sub-sample sx inside iff 2*sx >= t */
		int first = t <= 0 ? 0 : (t + 1) / 2;
		if (first < 4) n += 4 - first;
	}
	return n;
}

/* rounded rect, solid colour or vertical gradient (top!=bot), global alpha a */
static void fb_rrect2(int x, int y, int w, int h, int r, uint16_t top, uint16_t bot, unsigned a) {
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	for (int j = 0; j < h; j++) {
		uint16_t c = (top == bot) ? top : lerp565(top, bot, j, h - 1);
		int cj = j < r ? j : (j >= h - r ? h - 1 - j : -1);
		if (cj < 0) { fb_rect(x, y + j, w, 1, c, a); continue; }
		int edge[4];
		corner_row(cj, r, edge);
		for (int i = 0; i < r; i++) {
			unsigned cov = corner_cov(i, edge);
			if (cov) {
				unsigned aa = a * cov / 16;
				px(x + i, y + j, c, aa);
				px(x + w - 1 - i, y + j, c, aa);
			}
		}
		fb_rect(x + r, y + j, w - 2 * r, 1, c, a);
	}
}

static inline void fb_rrect(int x, int y, int w, int h, int r, uint16_t c, unsigned a) {
	fb_rrect2(x, y, w, h, r, c, c, a);
}

/* soft drop shadow: a few expanding translucent rounded rects */
static void fb_shadow(int x, int y, int w, int h, int r, unsigned strength) {
	for (int k = 3; k >= 1; k--)
		fb_rrect(x - k, y - k + 2, w + 2 * k, h + 2 * k, r + k, RGB(0, 0, 0), strength / (k + 1));
}

static void fb_disc(int cx, int cy, int r, uint16_t c, unsigned a) {
	int R = 2 * r;
	for (int y = -r; y < r; y++)
		for (int x = -r; x < r; x++) {
			int d2 = (2 * x + 1) * (2 * x + 1) + (2 * y + 1) * (2 * y + 1);
			if (d2 <= (R - 2) * (R - 2)) px(cx + x, cy + y, c, a);
			else if (d2 <= R * R) px(cx + x, cy + y, c, a / 2);
		}
}

/* ---------- text ---------- */

static const glyph_t *find_glyph(const font_t *f, unsigned cp) {
	if (f->n >= 95 && cp >= 32 && cp < 127) return &f->g[cp - 32];
	for (unsigned i = 0; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];
	return &f->g[f->n >= 95 ? '?' - 32 : 0];
}

static unsigned utf8_next(const char **s) {
	const unsigned char *p = (const unsigned char *)*s;
	unsigned c = *p++;
	if (c >= 0xe0) { c = ((c & 0x0f) << 12) | ((p[0] & 0x3f) << 6) | (p[1] & 0x3f); p += 2; }
	else if (c >= 0xc0) { c = ((c & 0x1f) << 6) | (p[0] & 0x3f); p += 1; }
	*s = (const char *)p;
	return c;
}

static int text_w(const font_t *f, const char *s) {
	int w = 0;
	while (*s) w += find_glyph(f, utf8_next(&s))->adv;
	return w;
}

static void draw_mask(int x, int y, int w, int h, const uint8_t *data, unsigned off, uint16_t c, unsigned a) {
	for (int r = 0; r < h; r++)
		for (int k = 0; k < w; k++) {
			unsigned i = r * w + k, v = data[off + (i >> 1)];
			v = (i & 1) ? (v & 15) : (v >> 4);
			if (v) px(x + k, y + r, c, v * 17 * a / 255);
		}
}

/* y = baseline; returns pen x after the text */
static int fb_text(const font_t *f, int x, int y, const char *s, uint16_t c, unsigned a) {
	while (*s) {
		const glyph_t *g = find_glyph(f, utf8_next(&s));
		if (g->w) draw_mask(x + g->xo, y + g->yo, g->w, g->h, f->data, g->off, c, a);
		x += g->adv;
	}
	return x;
}

static void fb_text_center(const font_t *f, int cx, int y, const char *s, uint16_t c, unsigned a) {
	fb_text(f, cx - text_w(f, s) / 2, y, s, c, a);
}

static void fb_icon(const icon_t *ic, int x, int y, uint16_t c, unsigned a) {
	draw_mask(x, y, ic->w, ic->h, ic->data, 0, c, a);
}

/* ---------- output ---------- */

#ifdef SIM
void sim_flush(const uint16_t *fb);
#endif
static void fb_flush(void) {
#ifdef SIM
	sim_flush(fb);
#endif
	lcd_cs(1);
	lcd_window(0, 0, LCD_W - 1, LCD_H - 1);
	const uint16_t *p = fb;
	for (int n = LCD_W * LCD_H; n; n--) {
		uint16_t c = *p++;
		REG(EXTMEM_DATA) = c >> 8;
		REG(EXTMEM_DATA) = c & 0xff;
	}
	lcd_cs(0);
	wd();
}

static void int_to_str(char *o, int v) {
	char t[12]; int n = 0;
	if (v < 0) { *o++ = '-'; v = -v; }
	do { t[n++] = '0' + v % 10; v /= 10; } while (v);
	while (n) *o++ = t[--n];
	*o = 0;
}
